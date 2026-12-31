"""Offline regression fixture. Virtual time includes a gap and a second shot."""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as directory:
    path = Path(directory) / "fixture.jsonl"
    def event(ms, kind, **data):
        return json.dumps(dict(ms=ms, kind=kind, data=data)) + "\n"

    rows = (event(0, "start", version=1)
            + event(0, "machine", state="idle")
            + event(100, "machine", state="espresso", substate="preinfusion", pressure=2)
            + event(140, "scale", weight=1.5)
            + event(400, "machine", state="espresso", substate="pouring", pressure=8)
            + event(800, "machine", state="idle")
            + event(7000, "machine", state="espresso", substate="pouring", pressure=9)
            + event(7400, "machine", state="idle")
            + event(7700, "end"))
    path.write_text(rows)
    cmd = [Path(sys.argv[1]).resolve(), "--replay-test", path]
    result = subprocess.check_output(cmd, timeout=5)
    assert b"shots=2 finished=2 offline=1" in result, result
    assert b"frames=4 samples=1" in result, result
    def image(ms):
        subprocess.run(cmd + [str(ms)], cwd=directory, check=True, timeout=5)
        return (Path(directory) / f"fixture-replay-{ms}.bmp").read_bytes()
    assert image(600) != image(0)
    assert image(600) == image(600)
    for invalid in ("", rows + "{", rows + event(1, "machine", state="idle")):
        path.write_text(invalid)
        assert subprocess.run(cmd, timeout=5).returncode == 1
