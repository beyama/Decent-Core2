"""Display Core2 diagnostic events without sending machine commands."""
import argparse
import re
import sys
import time


def events(lines, topic):
    prefixes = {
        "weighing": ("WEIGH ", "SCALE "),
        "workflow": ("WORKFLOW ", "DECAID "),
    }
    allowed = prefixes.get(topic, ("CORE2 ", "LINK ") + prefixes["weighing"] + prefixes["workflow"])
    for raw in lines:
        line = raw.decode("utf-8", errors="replace").strip()
        if not line.startswith(allowed):
            continue
        # The ESP diagnostic console shares this UART. Drop interleaved lines.
        fields = line.split()[3 if line.startswith("CORE2 ") else 1:]
        if fields and all(re.fullmatch(r"[a-zA-Z0-9]+=[a-zA-Z0-9_.-]+", field) for field in fields):
            yield line


def usb_lines(port):
    # Opening USB can reset the board. Retry through boot and between events.
    next_status = 0
    while True:
        now = time.monotonic()
        if now >= next_status:
            port.write(b"STATUS?\n")
            next_status = now + 2
        yield port.readline()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group()
    for topic in ("weighing", "workflow"):
        group.add_argument("--" + topic, dest="topic", action="store_const", const=topic)
    parser.add_argument("port", help="Core2 serial port or - for saved input on stdin")
    args = parser.parse_args()
    if args.port == "-":
        for line in events(sys.stdin.buffer, args.topic):
            print(line)
        return

    import serial
    with serial.Serial(port=None, baudrate=115200, timeout=1, write_timeout=2) as port:
        port.dtr = port.rts = False
        port.port = args.port
        port.open()
        print("Monitoring Core2 USB. Press Ctrl+C to stop.", file=sys.stderr)
        for line in events(usb_lines(port), args.topic):
            print(line, flush=True)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
