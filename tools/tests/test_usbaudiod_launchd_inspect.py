#!/usr/bin/env python3
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[2]
SCRIPT = ROOT / "tools" / "mbox2-usbaudiod-launchd-inspect.sh"
SOURCE = SCRIPT.read_text()


class LaunchdInspectSafetyTests(unittest.TestCase):
    def test_script_is_strict_bash(self):
        self.assertIn("set -euo pipefail", SOURCE)

    def test_only_read_only_launchctl_operations(self):
        self.assertIn("launchctl list", SOURCE)
        self.assertIn('launchctl print system', SOURCE)
        self.assertIn('launchctl print "gui/', SOURCE)
        self.assertNotIn("launchctl bootout", SOURCE)
        self.assertNotIn("launchctl bootstrap", SOURCE)
        self.assertNotIn("launchctl disable", SOURCE)
        self.assertNotIn("launchctl enable", SOURCE)
        self.assertNotIn("launchctl kickstart", SOURCE)

    def test_does_not_signal_or_escalate_privileges(self):
        self.assertNotIn("sudo", SOURCE)
        self.assertNotIn("/bin/kill", SOURCE)
        self.assertNotIn("pkill", SOURCE)

    def test_does_not_open_or_claim_usb(self):
        forbidden = (
            "USBInterfaceOpen",
            "USBInterfaceOpenSeize",
            "USBDeviceOpen",
            "DeviceRequest",
            "SetAlternateInterface",
            "IOUSB",
        )
        for token in forbidden:
            self.assertNotIn(token, SOURCE)

    def test_reports_read_only_boundary(self):
        self.assertIn("READ-ONLY COMPLETE", SOURCE)


if __name__ == "__main__":
    unittest.main()
