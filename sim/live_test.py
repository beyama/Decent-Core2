"""Loopback-only Decaid fixture. Never points a write at the user's tablet."""
from base64 import b64encode
from hashlib import sha1
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import socket
import select
from queue import Queue
import subprocess
import sys
import threading
import tempfile
import signal
from pathlib import Path
import time

state = "sleeping"
workflow = {"profileHash":"house", "profile": {"title": "House", "steps": []},
            "hotWaterData":{"targetTemperature":80,"volume":200,"duration":30,"flow":10},
            "rinseData":{"duration":5,"flow":6,"targetTemperature":90},
            "steamSettings":{"targetTemperature":160,"duration":45,"flow":2.5},
            "context": {"targetDoseWeight": 16, "targetYield": 32}}
events = []
cycle=None
patches = [
    {"profile":{"title":"Gentle and sweet","steps":[]}},
    {"rinseData":{"duration":6}},
    {"hotWaterData":{"targetTemperature":82}},
    {"hotWaterData":{"volume":190}},
    {"steamSettings":{"flow":2.4}},
    {"steamSettings":{"duration":50}},
    {"hotWaterData":{"volume":200}},
    {"steamSettings":{"flow":2.3}},
    {"context":{"targetDoseWeight":18.5}},
    {"profile":{"title":"TurboTurbo","target_weight":40,"steps":[]}},
    {"context":{"targetYield":37}},
    {"context":{"targetDoseWeight":16,"targetYield":32}},
    {"context":{"targetDoseWeight":17.4,"targetYield":34.8}},
]
started = None
awake = None
tared = None
stale = None
profiles = [
    {"id":"stock","isDefault":True,"profile":{"title":"Adaptive v2","target_weight":36,"steps":[]}},
    {"id":"sweet","profile":{"title":"Gentle and sweet","steps":[]}},
    {"id":"adaptive","profile":{"title":"Adaptive v2","target_weight":24,"steps":[]}},
    {"id":"turbo","profile":{"title":"TurboTurbo","target_weight":40,"steps":[]}},
]

class Handler(BaseHTTPRequestHandler):
    def respond(self, obj):
        payload = json.dumps(obj).encode()
        self.send_response(200)
        self.send_header("Content-Type","application/json")
        self.send_header("Content-Length",str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)

    def parse_request(self):
        if not super().parse_request():
            return False
        if testing_tank and (self.command != "GET" or self.path == "/api/v1/machine/waterLevels"):
            events.append((self.command,self.path))
        return True

    def do_GET(self):
        if self.path.startswith("/ws/"):
            return self.stream()
        if self.path.startswith("/api/v1/shots?"):
            complete = started and time.monotonic()-started>6
            return self.respond({"items":[{"id":"after" if complete else "before",
                                          "workflow":workflow,"stopReason":"targetWeight"}]})
        if self.path.endswith("/workflow"):
            if stale:
                return self.respond(stale)
            return self.respond(workflow)
        if self.path=="/api/v1/store/streamline-app/favorite-profiles":
            return self.respond({"0":"turbo","1":"stock","2":"sweet","3":"adaptive","4":None})
        if self.path.endswith("/profiles"):
            return self.respond(profiles)
        if self.path == "/api/v1/machine/info":
            return self.respond({"extra":{"refillKit":refill_kit}})
        if self.path.endswith("/machine/state"):
            return self.respond({"state":{"state":"idle" if started and time.monotonic()-started>=6 else state,"substate":"idle"}})
        self.send_error(404)

    def do_PUT(self):
        global state, started, tared, stale, awake, cycle
        events.append(self.path)
        if self.path == "/api/v1/machine/state/idle":
            state = "idle"
            awake = time.monotonic()
        elif self.path == "/api/v1/workflow":
            patch = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
            assert patch == patches.pop(0), patch
            time.sleep(0.25)  # Rapid taps arrive while the previous write is pending.
            if patch.get("profile",{}).get("title")=="Gentle and sweet":
                workflow.update(profileHash="sweet", profile=patch["profile"])
                workflow["context"].update(targetDoseWeight=17,targetYield=34)
                # Only the read-back supplies the new recipe.
                return self.respond({k:v for k,v in workflow.items() if k!="context"})
            # A complete profile PUT must succeed even if GET still serves
            # the previous profile until the next write.
            stale = None
            if "profile" in patch:
                stale = json.loads(json.dumps(workflow))
                workflow["profileHash"]="turbo"
            for section in ("hotWaterData","steamSettings","rinseData"):
                workflow[section].update(patch.get(section,{}))
            if "duration" in patch.get("steamSettings",{}): cycle=time.monotonic()+0.8
            workflow["context"].update(patch.get("context", {}))
            if "profile" in patch:
                workflow["profile"] = patch["profile"]
            # No workflow in this acknowledgement. The client must read back.
            if patch == {"hotWaterData":{"volume":190}}:
                return self.respond({})
            return self.respond(workflow)
        elif self.path == "/api/v1/machine/state/sleeping":
            state = "sleeping"
            started = time.monotonic() + 0.6
        elif self.path == "/api/v1/scale/tare":
            if events.count(self.path)==2: tared=time.monotonic()
        else:
            self.send_error(400)
            return
        self.respond({})

    def stream(self):
        if self.path == "/ws/v1/machine/waterLevels" and not testing_tank:
            return self.send_error(503)
        self.protocol_version = "HTTP/1.1"
        key = self.headers["Sec-WebSocket-Key"]+"258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
        self.send_response(101)
        self.send_header("Upgrade","websocket")
        self.send_header("Connection","Upgrade")
        self.send_header("Sec-WebSocket-Accept",b64encode(sha1(key.encode()).digest()).decode())
        self.end_headers()
        try:
            if self.path == "/ws/v1/machine/waterLevels":
                reports = Queue()
                subscriptions.put((reports,self.connection))
                while (report := reports.get()) is not None:
                    self.send_frame(report)
                return
            if testing_tank and self.path == "/ws/v1/machine/snapshot":
                machines.put(self.connection)
            while True:
                t = time.monotonic()-started if started else -1
                shot = 0 <= t < 6
                if "/scale/" in self.path:
                    w=18.5
                    if tared:
                        dt=time.monotonic()-tared
                        w=0 if dt<0.9 else 8 if dt<1.2 else 17.4 if dt<2.8 else 145 if dt<3.0 else 0.0
                    obj = {"weight":round(t*6,1) if shot else w}
                    if awake and 0.2 < time.monotonic()-awake < 0.9:
                        obj = {"status":"disconnected"}
                else:
                    mode="espresso" if shot else "idle" if t>=6 else state
                    # A stale sleeping snapshot follows the first idle frames.
                    if awake and 0.30 < time.monotonic()-awake < 0.75:
                        mode="sleeping"
                    elapsed=time.monotonic()-cycle if cycle else -1
                    if 0<=elapsed<5: mode="hotWater" if elapsed<2 else "steam" if elapsed<4 else "flush"
                    obj = {"state":{"state":mode},"steamTemperature":156,
                           "pressure":round(min(9,t*8),1),"flow":round(max(2,7-t),1),
                           "groupTemperature":93}
                self.send_frame(obj)
                time.sleep(.05)
        except OSError:
            pass

    def send_frame(self, obj):
        frame = obj if isinstance(obj,bytes) else json.dumps(obj,separators=(',',':')).encode()
        size=len(frame)
        header=bytes([129,size]) if size<126 else bytes([129,126])+size.to_bytes(2,"big")
        self.wfile.write(header+frame)


refill_kit = 1  # A number is not a confirmed boolean.
machines = Queue()
subscriptions = Queue()
testing_tank = False

def test_tank(client):
    global state, refill_kit
    def check_read_only(water):
        assert not select.select([water], [], [], 0)[0], "Unexpected client data on water socket"

    def expect(state, ml, auto=False):
        deadline = time.monotonic() + 5
        while True:
            client.stdin.write("\n")
            client.stdin.flush()
            mode, level, refill, frames, samples = client.stdout.readline().split()
            if (mode,int(level),bool(int(refill))) == (state,ml,auto):
                return int(frames),int(samples)
            assert time.monotonic() < deadline, (mode,level,refill)
            time.sleep(.05)

    reports, water = subscriptions.get(timeout=5)
    reports.put({"currentLevel":10})
    expect("idle",261)
    invalid = [b'{"currentLevel":20', {}, {"currentLevel":None}, {"currentLevel":"20"}, {"currentLevel":True}]
    for report in invalid:
        reports.put(report)
    time.sleep(.25)
    expect("idle",261)
    check_read_only(water)
    reports.put(None)
    expect("idle",-1)
    reports, water = subscriptions.get(timeout=5)
    for report in invalid:
        reports.put(report)
    time.sleep(.25)
    expect("idle",-1)
    reports.put({"currentLevel":20})
    expect("idle",537)
    for loss in ("sleep","disconnect"):
        check_read_only(water)
        if loss == "sleep":
            state = "sleeping"
            expect("sleeping",-1)
            state = "idle"
        else:
            machines.get(timeout=5).shutdown(socket.SHUT_RDWR)
            expect("idle",-1)
        fresh, water = subscriptions.get(timeout=5)
        reports.put({"currentLevel":0})  # Late frame from the old subscription
        reports.put(None)
        time.sleep(.25)
        expect("idle",-1)
        reports = fresh
        reports.put({"currentLevel":10})
        expect("idle",261)
    reports.put({"currentLevel":10})
    frames, samples = expect("idle",261)
    time.sleep(16)  # No water changes while machine and scale keep streaming.
    after_frames, after_samples = expect("idle",261)
    assert after_frames > frames and after_samples > samples
    refill_kit = True
    expect("idle",261,True)
    check_read_only(water)
    reports.put(None)
    assert not events

with ThreadingHTTPServer(("127.0.0.1",0),Handler) as server:
    threading.Thread(target=server.serve_forever,daemon=True).start()
    state = "idle"
    testing_tank = True
    with subprocess.Popen([sys.argv[1],"--test-tank",str(server.server_port)],
                          stdin=subprocess.PIPE,stdout=subprocess.PIPE,text=True) as client:
        try:
            test_tank(client)
        finally:
            client.terminate()
    refill_kit = False
    testing_tank = False
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / "session.jsonl"
        state = "idle"
        with subprocess.Popen([sys.argv[1], "--record", f"127.0.0.1:{server.server_port}", path]) as rec:
            def wait_for(mode):
                deadline = time.monotonic() + 5
                while time.monotonic() < deadline and rec.poll() is None:
                    if path.exists():
                        lines = path.read_bytes().split(b"\n")[:-1]
                        rows = [json.loads(line) for line in lines]
                        if ({"workflow", "scale", "state"} <= {r["kind"] for r in rows}
                                and sum(r["kind"] == "machine" and r["data"]["state"] == mode
                                        for r in rows) >= 5):
                            return
                    time.sleep(.05)
                raise AssertionError(f"Missing recorded state {mode}")
            try:
                wait_for("idle")
                state = "espresso"
                wait_for("espresso")
                state = "idle"
                time.sleep(.45)
            finally:
                if rec.poll() is None:
                    rec.send_signal(signal.SIGINT)
                    try:
                        rec.wait(timeout=4)
                    except subprocess.TimeoutExpired:
                        rec.kill()
                        raise
            assert rec.returncode == 0
        rows = [json.loads(line) for line in path.read_bytes().splitlines()]
        assert rows[-1]["kind"] == "end" and not events
        assert b"House" not in path.read_bytes()
        assert all(a["ms"] <= b["ms"] for a,b in zip(rows,rows[1:]))
        replay = [sys.argv[1], "--replay-test", path]
        result = subprocess.check_output(replay, timeout=5)
        assert b"shots=1 finished=1 offline=0" in result, result
        assert result == subprocess.check_output(replay, timeout=5)
        assert not events
    state = "sleeping"
    subprocess.run([sys.argv[1],"--test-live",str(server.server_port)],check=True,timeout=44)
    assert not patches
    assert events == (["/api/v1/machine/state/idle"] + ["/api/v1/workflow"] * 8 + ["/api/v1/scale/tare"] +
                      ["/api/v1/workflow"] * 4 + ["/api/v1/scale/tare","/api/v1/workflow","/api/v1/machine/state/sleeping"]), events
