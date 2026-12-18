#!/usr/bin/env python3
"""Offline source-contract checks for pinned upstream and derived MboxDIY code.

These tests parse/transform source text only. They never execute driver code or
communicate with a USB device.
"""
from pathlib import Path
import importlib.util
import re
import sys
import unittest

ROOT = Path(__file__).resolve().parents[2]
UPSTREAM = ROOT / "third_party" / "mbox2-macos-driver"
GENERATOR = ROOT / "tools" / "mboxdiy-validation" / "make-safe-variant.py"
SPEC = importlib.util.spec_from_file_location("make_safe_variant", GENERATOR)
if SPEC is None or SPEC.loader is None:
    raise RuntimeError("Cannot load safe-variant generator")
MODULE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(MODULE)
make_variant = MODULE.make_variant

SOURCE = (UPSTREAM / "MboxDIY.c").read_text(encoding="utf-8")
SAFE_SOURCE = make_variant(SOURCE)
INSTALL = (UPSTREAM / "install.sh").read_text(encoding="utf-8")
PACKAGE = (UPSTREAM / "make_installer.sh").read_text(encoding="utf-8")
HELPER = (UPSTREAM / "helper" / "mboxdiy-helper.c").read_text(encoding="utf-8")
PLIST = (UPSTREAM / "Info.plist").read_text(encoding="utf-8")


def function_body(source: str, signature: str) -> str:
    start = source.index(signature)
    opening = source.index("{", start)
    depth = 0
    for index in range(opening, len(source)):
        if source[index] == "{":
            depth += 1
        elif source[index] == "}":
            depth -= 1
            if depth == 0:
                return source[opening + 1:index]
    raise AssertionError(f"Unclosed function: {signature}")


class MboxDIYSourceClaims(unittest.TestCase):
    def test_device_identity_and_firmware_floor_documented(self):
        self.assertRegex(SOURCE, r"#define\s+VID\s+0x0dba")
        self.assertRegex(SOURCE, r"#define\s+PID\s+0x3000")

    def test_upstream_ready_query_is_linux_style_18_byte_request(self):
        body = function_body(SOURCE, "static int usb_start(void)")
        self.assertIn("UInt8 resp[0x12]", body)
        self.assertRegex(body, r"ctl\(0xC0,\s*0x85,\s*0x0001,\s*0x0000,\s*resp,\s*sizeof resp\)")
        self.assertIn("resp[0] == 0x02", body)

    def test_upstream_ready_failure_is_not_a_startup_gate(self):
        body = function_body(SOURCE, "static int usb_start(void)")
        ready_log = body.index('LOG("boot')
        set_config = body.index("SetConfiguration(uDev, 1)")
        self.assertLess(ready_log, set_config)
        self.assertIn("no READY reply, continuing", body)
        self.assertNotRegex(body[:set_config], r"if\s*\(\s*!ready\s*\)\s*return")

    def test_audio_interfaces_alt_settings_and_endpoints(self):
        self.assertRegex(SOURCE, r"#define\s+CAP_IFACE\s+4")
        self.assertRegex(SOURCE, r"#define\s+CAP_ALT\s+2")
        self.assertRegex(SOURCE, r"#define\s+PLAY_IFACE\s+2")
        self.assertRegex(SOURCE, r"#define\s+PLAY_ALT\s+2")
        self.assertRegex(SOURCE, r"#define\s+CAP_EP\s+0x85")
        self.assertRegex(SOURCE, r"#define\s+PLAY_EP\s+0x03")
        self.assertIn("SetAlternateInterface(uIntf, CAP_ALT)", SOURCE)
        self.assertIn("SetAlternateInterface(oIntf, PLAY_ALT)", SOURCE)

    def test_48khz_endpoint_requests_are_present(self):
        body = function_body(SOURCE, "static int usb_start(void)")
        self.assertIn("UInt8 eps[] = { CAP_EP, 0x86, 0x03 }", body)
        self.assertIn("UInt8 sr[3] = { 0x80, 0xbb, 0x00 }", body)
        self.assertIn("ctl(0x22, 0x01, 0x0100, eps[k], sr, 3)", body)

    def test_duplex_hal_path_exists_despite_stale_input_only_header(self):
        self.assertIn("kObjectID_OutStream", SOURCE)
        self.assertIn("play_open(", SOURCE)
        self.assertIn("out_submit(", SOURCE)
        self.assertIn("streaming (playback", SOURCE)

    def test_upstream_main_plugin_does_not_signal_usbaudiod(self):
        self.assertNotRegex(SOURCE, r"\bkill\s*\(")
        self.assertIn("iface_held_by_usbaudiod", SOURCE)
        self.assertRegex(HELPER, r"kill\s*\([^;]*SIGTERM")

    def test_installer_paths_are_not_safe_validation_commands(self):
        self.assertIn("sudo", INSTALL)
        self.assertIn("launchctl bootstrap", INSTALL)
        self.assertIn("coreaudiod", INSTALL)
        self.assertIn("helper/mboxdiy-helper.c", PACKAGE)
        self.assertIn("postinstall", PACKAGE)

    def test_probe_seize_fallback_is_not_part_of_main_plugin(self):
        probe = (UPSTREAM / "tools" / "mbox2probe.c").read_text(encoding="utf-8")
        self.assertRegex(probe, r"USBInterfaceOpenSeize")
        self.assertNotRegex(SOURCE, r"USBInterfaceOpenSeize")

    def test_hal_bundle_declares_usb_user_clients(self):
        self.assertIn("AudioServerPlugIn_IOKitUserClients", PLIST)
        self.assertIn("AppleUSBHostDeviceUserClient", PLIST)
        self.assertIn("AppleUSBHostInterfaceUserClient", PLIST)

    def test_safe_variant_is_usb_disabled_by_default(self):
        self.assertIn("#define MBOXDIY_ENABLE_USB 0", SAFE_SOURCE)
        body = function_body(SAFE_SOURCE, "static int usb_start(void)")
        self.assertRegex(body, r"#if !MBOXDIY_ENABLE_USB\s+LOG\(")
        self.assertIn("no device or interface operations performed", body)

    def test_safe_variant_has_no_configuration_reset_or_ownership_wait(self):
        body = function_body(SAFE_SOURCE, "static int usb_start(void)")
        self.assertNotIn("SetConfiguration(", body)
        self.assertNotIn("iface_held_by_usbaudiod(", body)
        self.assertNotIn("for (;;)", body)
        self.assertNotIn("usleep(", body)

    def test_safe_variant_requires_ready_and_opens_interfaces_once(self):
        body = function_body(SAFE_SOURCE, "static int usb_start(void)")
        self.assertEqual(body.count("try_open_iface("), 2)
        self.assertIn("r != kIOReturnSuccess || uLastControlBytes != sizeof resp || resp[0] != 0x02", body)
        self.assertIn("stage=ready", body)
        self.assertIn("stage=interface-open", body)

    def test_safe_variant_logs_usb_transfer_count(self):
        self.assertIn("transferred=%u", SAFE_SOURCE)
        self.assertIn("r.wLenDone", SAFE_SOURCE)
        self.assertIn("uLastControlBytes != sizeof resp", SAFE_SOURCE)

    def test_safe_variant_has_no_seize_or_service_termination(self):
        self.assertNotIn("USBInterfaceOpenSeize", SAFE_SOURCE)
        self.assertNotIn("iface_held_by_usbaudiod", SAFE_SOURCE)
        self.assertNotRegex(SAFE_SOURCE, r"\bkill\s*\(")


if __name__ == "__main__":
    unittest.main(verbosity=2)
