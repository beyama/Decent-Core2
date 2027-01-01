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
    # Preparation must not enter the graph. The tail can change only the yield.
    def shot(start, end, tail=4, grams=20.5):
        path.write_text(event(0, "start", version=1)
            + event(0, "machine", state="idle")
            + event(100, "machine", state="espresso", substate="preparingForShot", flow=3)
            + event(120, "scale", weight=58.3)
            + event(350, "scale", weight=0)
            + event(start, "machine", state="espresso", substate="preinfusion",
                    pressure=1, timestamp="2026-01-01T23:59:59.800123")
            + event(end, "machine", state="espresso", substate="pouring",
                    pressure=7, timestamp="2026-01-02T00:00:00.500789")
            + event(1800, "machine", state="espresso", substate="pouringDone", pressure=tail)
            + event(1900, "scale", weight=grams)
            + event(2300, "machine", state="idle")
            + event(2600, "end"))
    shot(700, 1400)
    assert image(300) == image(600)
    finished = image(2500)
    shot(900, 1200, tail=1)
    assert image(2500) == finished
    path.write_text(path.read_text().replace("00:00:00.500789", "00:00:01.500789"))
    assert image(2500) != finished
    shot(900, 1200, grams=21)
    assert image(2500) != finished

    # A direct pour can arrive in a burst between two UI updates. Compare
    # the traces separately so a timer change cannot hide a missing line.
    def graph(bmp):
        offset = int.from_bytes(bmp[10:14], "little")
        # SDL saves bottom-up, uncompressed rows at the native 320 x 240 size.
        stride = 320 * int.from_bytes(bmp[28:30], "little") // 8
        return bmp[offset + (240-126)*stride:offset + (240-32)*stride]

    def direct_pour(start, end):
        shot(start, end)
        path.write_text(path.read_text().replace("preinfusion", "pouring"))
        return graph(image(2500))

    expected = direct_pour(700, 1400)
    assert expected != graph(image(300))
    assert direct_pour(701, 702) == expected
    assert direct_pour(700, 1799) == expected

    for invalid in ("", rows + "{", rows + event(1, "machine", state="idle")):
        path.write_text(invalid)
        assert subprocess.run(cmd, timeout=5).returncode == 1
