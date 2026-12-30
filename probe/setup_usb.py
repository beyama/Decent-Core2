"""One-shot setup for the Core2 Decaid probe. Wi-Fi credentials stay in RAM."""
import argparse
import getpass
import ipaddress
import json
import re
import sys
import time

import serial


def payload(ssid, password, ip):
    if not 1 <= len(ssid.encode()) <= 32 or len(password.encode()) > 64:
        raise ValueError("SSID oder Passwort zu lang oder SSID leer")
    address = ipaddress.IPv4Address(ip)
    if not address.is_private or address.is_loopback or address.is_unspecified:
        raise ValueError("Bitte die lokale IPv4-Adresse des Tablets eingeben.")
    return (json.dumps(dict(ssid=ssid, password=password, ip=str(address)),
                       ensure_ascii=False) + "\n").encode()


def identify(device):
    device.reset_input_buffer()
    # Opening some CH9102 ports resets the ESP32. Boot messages can arrive
    # faster than the application starts, so use a deadline, not a line count.
    deadline = time.monotonic() + 8
    while time.monotonic() < deadline:
        device.write(b"PROBE?\n")
        until = time.monotonic() + 0.6
        while time.monotonic() < until:
            line = device.readline()
            if line.startswith(b"CORE2 ready "):
                return line.decode("ascii", "replace").strip()
    raise RuntimeError("Core2-Testfirmware antwortet nicht. Keine WLAN-Daten gesendet.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("port")
    parser.add_argument("ip", type=ipaddress.IPv4Address)
    parser.add_argument("--verify-touch", action="store_true",
                        help="Nach der ersten Messung auf eine Wiederholung per Touch warten")
    args = parser.parse_args()
    if not sys.stdin.isatty():
        raise RuntimeError("Bitte im eigenen Terminal starten.")
    print("Core2 · Decaid-Test auf", args.ip)
    print("WLAN-Daten gehen per USB an den Core2 und gelten bis zum Neustart.")
    with serial.Serial(port=None, baudrate=115200, timeout=0.6, write_timeout=2) as device:
        device.port = args.port
        device.dtr = device.rts = False
        device.open()
        print(identify(device))
        while True:
            ssid = input("WLAN-Name (2,4 GHz): ")
            password = getpass.getpass("WLAN-Passwort (Eingabe bleibt unsichtbar): ")
            device.write(payload(ssid, password, args.ip))
            del password, ssid
            verify = args.verify_touch
            end = time.monotonic() + 40
            while time.monotonic() < end:
                line = device.readline().decode("utf-8", "replace").strip()
                if line == "CONFIG rejected" or line == "WLAN: Fehlgeschlagen":
                    print("WLAN-Einrichtung fehlgeschlagen. Noch einmal versuchen.")
                    break
                if line == "CHECK finished":
                    if verify:
                        verify = False
                        end = time.monotonic() + 180
                        print("Bitte jetzt auf dem Core2 unten auf »Erneut pruefen« tippen.")
                        continue
                    print("Fertig. Auf dem Display kannst du den Test erneut starten.")
                    return
                if re.match(r"^(WLAN:|Decaid:|Maschine:|GET /api/v1/|TOUCH )", line):
                    print(line)
            else:
                raise RuntimeError("Keine abschließende Antwort vom Core2.")


if __name__ == "__main__":
    try:
        main()
    except (OSError, RuntimeError, ValueError, KeyboardInterrupt) as exc:
        sys.exit(str(exc) or "Abgebrochen")
