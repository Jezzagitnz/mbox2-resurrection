#!/usr/bin/env python3
"""Read-only USB configuration-descriptor auditor for Mbox 2 research.

This tool parses a descriptor blob already saved to disk. It does not open USB
devices, issue control requests, change configuration/alternate settings, or
claim that the Linux-derived Mbox profile is confirmed on macOS.
"""
from __future__ import annotations

import argparse
import json
import sys
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import List, Optional

USB_DT_CONFIG = 0x02
USB_DT_INTERFACE = 0x04
USB_DT_ENDPOINT = 0x05

TRANSFER_TYPES = {
    0: "control",
    1: "isochronous",
    2: "bulk",
    3: "interrupt",
}


class DescriptorError(ValueError):
    pass


@dataclass
class Endpoint:
    address: int
    attributes: int
    max_packet_size_raw: int
    interval: int

    @property
    def synchronization_type(self) -> Optional[str]:
        if self.transfer_type != "isochronous":
            return None
        return {
            0: "none",
            1: "asynchronous",
            2: "adaptive",
            3: "synchronous",
        }[(self.attributes >> 2) & 0x03]

    @property
    def usage_type(self) -> Optional[str]:
        if self.transfer_type != "isochronous":
            return None
        return {
            0: "data",
            1: "feedback",
            2: "implicit_feedback_data",
            3: "reserved",
        }[(self.attributes >> 4) & 0x03]

    @property
    def direction(self) -> str:
        return "IN" if self.address & 0x80 else "OUT"

    @property
    def transfer_type(self) -> str:
        return TRANSFER_TYPES[self.attributes & 0x03]

    @property
    def endpoint_number(self) -> int:
        return self.address & 0x0F

    @property
    def max_packet_size(self) -> int:
        # Preserve the raw value too; high-bandwidth transaction bits are
        # meaningful for high-speed endpoints and must not be silently lost.
        return self.max_packet_size_raw & 0x07FF


@dataclass
class OpaqueDescriptor:
    offset: int
    descriptor_type: int
    raw_hex: str


@dataclass
class AlternateSetting:
    interface_number: int
    alternate_setting: int
    interface_class: int
    interface_subclass: int
    interface_protocol: int
    declared_endpoint_count: int
    endpoints: List[Endpoint]
    additional_descriptors: List[OpaqueDescriptor]


def parse_configuration(data: bytes) -> List[AlternateSetting]:
    """Parse interface and endpoint descriptors from one config descriptor."""
    if len(data) < 9:
        raise DescriptorError("configuration descriptor is shorter than 9 bytes")
    if data[1] != USB_DT_CONFIG:
        raise DescriptorError("input does not begin with a configuration descriptor")
    if data[0] < 9:
        raise DescriptorError("invalid configuration descriptor bLength")

    declared_total = int.from_bytes(data[2:4], "little")
    if declared_total < data[0]:
        raise DescriptorError("wTotalLength is smaller than the configuration header")
    if declared_total > len(data):
        raise DescriptorError(
            "descriptor blob is truncated: wTotalLength exceeds supplied bytes"
        )

    limit = declared_total
    offset = 0
    current: Optional[AlternateSetting] = None
    settings: List[AlternateSetting] = []
    declared_interfaces = data[4]

    while offset < limit:
        if offset + 2 > limit:
            raise DescriptorError("truncated descriptor header at offset 0x%x" % offset)
        length = data[offset]
        descriptor_type = data[offset + 1]
        if length < 2:
            raise DescriptorError("invalid bLength at offset 0x%x" % offset)
        end = offset + length
        if end > limit:
            raise DescriptorError("descriptor overruns wTotalLength at offset 0x%x" % offset)

        if descriptor_type == USB_DT_CONFIG:
            if offset != 0 or length < 9:
                raise DescriptorError("unexpected or malformed configuration descriptor")
        elif descriptor_type == USB_DT_INTERFACE:
            if length < 9:
                raise DescriptorError("short interface descriptor at offset 0x%x" % offset)
            current = AlternateSetting(
                interface_number=data[offset + 2],
                alternate_setting=data[offset + 3],
                interface_class=data[offset + 5],
                interface_subclass=data[offset + 6],
                interface_protocol=data[offset + 7],
                declared_endpoint_count=data[offset + 4],
                endpoints=[],
                additional_descriptors=[],
            )
            key = (current.interface_number, current.alternate_setting)
            if any((item.interface_number, item.alternate_setting) == key for item in settings):
                raise DescriptorError(
                    "duplicate interface/alternate-setting pair %d/%d" % key
                )
            settings.append(current)
        elif descriptor_type == USB_DT_ENDPOINT:
            if length < 7:
                raise DescriptorError("short endpoint descriptor at offset 0x%x" % offset)
            if current is None:
                raise DescriptorError("endpoint descriptor appears before an interface")
            current.endpoints.append(
                Endpoint(
                    address=data[offset + 2],
                    attributes=data[offset + 3],
                    max_packet_size_raw=int.from_bytes(data[offset + 4:offset + 6], "little"),
                    interval=data[offset + 6],
                )
            )
        elif current is not None:
            # Preserve class-specific and other descriptors verbatim. Their
            # semantics are deliberately not inferred by this generic parser.
            current.additional_descriptors.append(
                OpaqueDescriptor(
                    offset=offset,
                    descriptor_type=descriptor_type,
                    raw_hex=data[offset:end].hex(" "),
                )
            )
        offset = end

    actual_interfaces = len(set(item.interface_number for item in settings))
    if actual_interfaces != declared_interfaces:
        raise DescriptorError(
            "bNumInterfaces declares %d distinct interfaces but found %d" %
            (declared_interfaces, actual_interfaces)
        )

    for alt in settings:
        if len(alt.endpoints) != alt.declared_endpoint_count:
            raise DescriptorError(
                "interface %d alt %d declares %d endpoints but contains %d" %
                (alt.interface_number, alt.alternate_setting,
                 alt.declared_endpoint_count, len(alt.endpoints))
            )
        addresses = [ep.address for ep in alt.endpoints]
        if len(addresses) != len(set(addresses)):
            raise DescriptorError(
                "duplicate endpoint address in interface %d alt %d" %
                (alt.interface_number, alt.alternate_setting)
            )

    return settings


def mbox_reference_findings(settings: List[AlternateSetting]) -> List[str]:
    """Compare against tentative Linux-quirk references; never alters parsing."""
    findings: List[str] = []
    expected = [
        (2, 2, 0x03, "OUT", "playback"),
        (4, 2, 0x85, "IN", "capture"),
    ]
    for interface, alternate, address, direction, label in expected:
        candidates = [
            alt for alt in settings
            if alt.interface_number == interface
            and alt.alternate_setting == alternate
        ]
        if not candidates:
            findings.append(
                "REFERENCE NOT FOUND: interface %d alt %d (%s)" %
                (interface, alternate, label)
            )
            continue
        endpoints = [ep for alt in candidates for ep in alt.endpoints]
        if not any(ep.address == address and ep.direction == direction for ep in endpoints):
            findings.append(
                "REFERENCE MISMATCH: interface %d alt %d expected endpoint 0x%02X %s (%s)" %
                (interface, alternate, address, direction, label)
            )
        else:
            findings.append(
                "REFERENCE MATCH: interface %d alt %d endpoint 0x%02X %s (%s)" %
                (interface, alternate, address, direction, label)
            )
    findings.append(
        "NOTE: reference expectations come from the Linux Mbox 2 quirk; "
        "they are not proof of original-driver or modern-macOS behaviour."
    )
    return findings


def describe(settings: List[AlternateSetting]) -> dict:
    return {
        "alternate_settings": [
            {
                "interface_number": alt.interface_number,
                "alternate_setting": alt.alternate_setting,
                "interface_class": "0x%02X" % alt.interface_class,
                "interface_subclass": "0x%02X" % alt.interface_subclass,
                "interface_protocol": "0x%02X" % alt.interface_protocol,
                "endpoints": [
                    {
                        **asdict(ep),
                        "address_hex": "0x%02X" % ep.address,
                        "direction": ep.direction,
                        "endpoint_number": ep.endpoint_number,
                        "transfer_type": ep.transfer_type,
                        "max_packet_size": ep.max_packet_size,
                        "synchronization_type": ep.synchronization_type,
                        "usage_type": ep.usage_type,
                    }
                    for ep in alt.endpoints
                ],
                "additional_descriptors": [
                    {
                        **asdict(desc),
                        "descriptor_type_hex": "0x%02X" % desc.descriptor_type,
                    }
                    for desc in alt.additional_descriptors
                ],
            }
            for alt in settings
        ]
    }


def main(argv: Optional[List[str]] = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("descriptor_file", type=Path, help="saved binary configuration descriptor")
    parser.add_argument(
        "--check-mbox-reference",
        action="store_true",
        help="compare with tentative Linux-quirk interface/endpoint references",
    )
    parser.add_argument("--json", action="store_true", help="emit JSON")
    args = parser.parse_args(argv)

    try:
        data = args.descriptor_file.read_bytes()
        settings = parse_configuration(data)
    except (OSError, DescriptorError) as error:
        print("descriptor audit failed: %s" % error, file=sys.stderr)
        return 2

    result = describe(settings)
    if args.check_mbox_reference:
        result["reference_findings"] = mbox_reference_findings(settings)

    if args.json:
        print(json.dumps(result, indent=2))
    else:
        for alt in settings:
            print(
                "Interface %d alt %d class=%02X/%02X/%02X" % (
                    alt.interface_number, alt.alternate_setting,
                    alt.interface_class, alt.interface_subclass,
                    alt.interface_protocol,
                )
            )
            if not alt.endpoints:
                print("  (no endpoints)")
            for ep in alt.endpoints:
                print(
                    "  EP 0x%02X %-3s %-11s max_packet=%d raw=0x%04X interval=%d" % (
                        ep.address, ep.direction, ep.transfer_type,
                        ep.max_packet_size, ep.max_packet_size_raw, ep.interval,
                    )
                )
        if args.check_mbox_reference:
            print("\nReference comparison:")
            for finding in result["reference_findings"]:
                print("  " + finding)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
