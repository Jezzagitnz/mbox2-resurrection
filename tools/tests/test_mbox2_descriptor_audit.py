import sys
import unittest
from pathlib import Path

# Allow discovery from the repository root while the module lives in tools/.
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from mbox2_descriptor_audit import (
    DescriptorError,
    mbox_reference_findings,
    parse_configuration,
)


def descriptor_blob():
    # Configuration header + playback interface 2/alt 2 + EP 0x03,
    # capture interface 4/alt 2 + EP 0x85.
    parts = [
        bytes([9, 2, 41, 0, 2, 1, 0, 0x80, 50]),
        bytes([9, 4, 2, 2, 1, 1, 2, 0, 0]),
        bytes([7, 5, 0x03, 0x05, 0xC0, 0x00, 1]),
        bytes([9, 4, 4, 2, 1, 1, 2, 0, 0]),
        bytes([7, 5, 0x85, 0x05, 0xC0, 0x00, 1]),
    ]
    return b"".join(parts)


class DescriptorAuditTests(unittest.TestCase):
    def test_parses_interface_alternate_and_endpoint(self):
        settings = parse_configuration(descriptor_blob())
        self.assertEqual(len(settings), 2)
        self.assertEqual(settings[0].interface_number, 2)
        self.assertEqual(settings[0].alternate_setting, 2)
        self.assertEqual(settings[0].endpoints[0].address, 0x03)
        self.assertEqual(settings[0].endpoints[0].direction, "OUT")
        self.assertEqual(settings[0].endpoints[0].transfer_type, "isochronous")
        self.assertEqual(settings[1].endpoints[0].address, 0x85)
        self.assertEqual(settings[1].endpoints[0].direction, "IN")

    def test_reference_check_reports_matches_without_claiming_validation(self):
        findings = mbox_reference_findings(parse_configuration(descriptor_blob()))
        self.assertTrue(any(item.startswith("REFERENCE MATCH: interface 2") for item in findings))
        self.assertTrue(any(item.startswith("REFERENCE MATCH: interface 4") for item in findings))
        self.assertTrue(any("not proof" in item for item in findings))

    def test_rejects_truncated_blob(self):
        with self.assertRaises(DescriptorError):
            parse_configuration(descriptor_blob()[:-1])

    def test_rejects_endpoint_before_interface(self):
        malformed = bytes([9, 2, 16, 0, 1, 1, 0, 0x80, 50,
                           7, 5, 0x81, 2, 64, 0, 0])
        with self.assertRaises(DescriptorError):
            parse_configuration(malformed)

    def test_rejects_declared_endpoint_count_mismatch(self):
        malformed = bytearray(descriptor_blob())
        malformed[13] = 2  # interface 2 declares two endpoints, but has one
        with self.assertRaises(DescriptorError):
            parse_configuration(bytes(malformed))

    def test_rejects_declared_interface_count_mismatch(self):
        malformed = bytearray(descriptor_blob())
        malformed[4] = 3  # only two distinct interface numbers are present
        with self.assertRaises(DescriptorError):
            parse_configuration(bytes(malformed))

    def test_rejects_duplicate_interface_alternate_pair(self):
        blob = descriptor_blob()
        duplicate = bytes([9, 4, 2, 2, 0, 1, 2, 0, 0])
        malformed = bytearray(blob + duplicate)
        malformed[2:4] = len(malformed).to_bytes(2, "little")
        with self.assertRaises(DescriptorError):
            parse_configuration(bytes(malformed))


if __name__ == "__main__":
    unittest.main()
