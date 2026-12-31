"""Loopback-only Decaid fixture. Never points a write at the user's tablet."""
from base64 import b64encode
from hashlib import sha1
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import subprocess
import sys
import threading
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

    def do_GET(self):
        global stale
        if self.path.startswith("/ws/"):
            return self.stream()
        if self.path.startswith("/api/v1/shots?"):
            complete = started and time.monotonic()-started>6
            return self.respond({"items":[{"id":"after" if complete else "before",
                                          "workflow":workflow,"stopReason":"targetWeight"}]})
        if self.path.endswith("/workflow"):
            if stale:
                old, stale = stale, None
                return self.respond(old)
            return self.respond(workflow)
        if self.path=="/api/v1/store/streamline-app/favorite-profiles":
            return self.respond({"0":"turbo","1":"stock","2":"sweet","3":"adaptive","4":None})
        if self.path.endswith("/profiles"):
            return self.respond(profiles)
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
        self.protocol_version = "HTTP/1.1"
        key = self.headers["Sec-WebSocket-Key"]+"258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
        self.send_response(101)
        self.send_header("Upgrade","websocket")
        self.send_header("Connection","Upgrade")
        self.send_header("Sec-WebSocket-Accept",b64encode(sha1(key.encode()).digest()).decode())
        self.end_headers()
        try:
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
                frame = json.dumps(obj,separators=(',',':')).encode()
                size=len(frame)
                header=bytes([129,size]) if size<126 else bytes([129,126])+size.to_bytes(2,"big")
                self.wfile.write(header+frame)
                time.sleep(.05)
        except OSError:
            pass

with ThreadingHTTPServer(("127.0.0.1",0),Handler) as server:
    threading.Thread(target=server.serve_forever,daemon=True).start()
    subprocess.run([sys.argv[1],"--test-live",str(server.server_port)],check=True,timeout=44)
    assert not patches
    assert events == (["/api/v1/machine/state/idle"] + ["/api/v1/workflow"] * 7 + ["/api/v1/scale/tare"] +
                      ["/api/v1/workflow"] * 4 + ["/api/v1/scale/tare","/api/v1/workflow","/api/v1/machine/state/sleeping"]), events
