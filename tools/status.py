"""Read-only status probe for the Core2 demo (some USB adapters reset on open)."""
import sys
import time
import serial

with serial.Serial(port=None, baudrate=115200, timeout=0.4, write_timeout=2) as port:
    port.port = sys.argv[1]
    port.dtr = port.rts = False
    port.open()
    deadline = time.monotonic() + 8
    while time.monotonic() < deadline:
        port.write(b"STATUS?\n")
        line = port.readline().decode("utf-8", "replace").strip()
        if line:
            print(line)
        if line.startswith("CORE2 DEMO ") and "touch=1" in line:
            break
    else:
        sys.exit("Keine Antwort der Touch-Demo. Port und Firmware prüfen.")
