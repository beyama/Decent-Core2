import json
import sys
import unittest
from pathlib import Path
from unittest.mock import Mock, patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import setup_usb


class SetupTest(unittest.TestCase):
    def test_wire_format(self):
        message = setup_usb.payload("Küche", 'example"\\pw', "192.168.10.22")
        self.assertEqual(len(message.splitlines()), 1)
        self.assertEqual(json.loads(message), dict(ssid="Küche", password='example"\\pw',
                                                  ip="192.168.10.22"))

    def test_reject_invalid_addresses_and_oversize_fields(self):
        for ssid, pw, ip in [("a", "pw", "127.0.0.1"), ("a", "pw", "8.8.8.8"),
                             ("a", "", "not-an-ip"), ("", "", "192.168.0.1"),
                             ("ä" * 17, "", "192.168.0.1"), ("a", "b" * 65, "10.0.0.1")]:
            with self.assertRaises(ValueError):
                setup_usb.payload(ssid, pw, ip)

    def test_wrong_device(self):
        device = Mock()
        device.readline.return_value = b"unrelated serial device\n"
        with patch("setup_usb.time.monotonic", side_effect=[0, 0, 0, 0, 1, 9]), self.assertRaises(RuntimeError):
            setup_usb.identify(device)
        for args in device.write.call_args_list:
            self.assertEqual(args[0], (b"PROBE?\n",))

    def test_boot_noise(self):
        device = Mock()
        device.readline.side_effect = [b"boot\n"] * 30 + [b"CORE2 ready 320x240 touch=1\n"]
        self.assertEqual(setup_usb.identify(device), "CORE2 ready 320x240 touch=1")


if __name__ == "__main__":
    unittest.main()
