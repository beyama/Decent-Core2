"""Exercise the same event filters with a simulator trace and saved USB lines."""
import os
from pathlib import Path
import subprocess
import sys

monitor = Path(__file__).resolve().parents[1] / "tools" / "monitor.py"
trace = subprocess.check_output([sys.argv[1], "--test"], env=dict(os.environ, CORE2_TRACE="1"))
trace += b"boot noise\nLINK ageMs=1\r\nSCALE connected=1\nDECAID wifi=1\n"
def filtered(*flags):
    return subprocess.check_output([sys.executable, monitor, *flags, "-"], input=trace)

weigh = filtered("--weighing")
workflow = filtered("--workflow")
assert b"phase=stable" in weigh and b"phase=finished" in weigh and b"reason=cancelled" in weigh, weigh
assert b"SCALE connected" in weigh and b"WORKFLOW " not in weigh
assert b"event=skipped" in workflow and b"event=confirmed" in workflow, workflow
assert b"DECAID wifi" in workflow and b"WEIGH " not in workflow
assert b"LINK " in filtered() and b"boot noise" not in filtered()
