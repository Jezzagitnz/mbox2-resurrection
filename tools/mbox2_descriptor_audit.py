#!/usr/bin/env python3
"""Audit the preserved original Digidesign Mbox 2 USB configuration descriptor."""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
from pathlib import Path

EXPECTED_LENGTH = 646
EXPECTED_SHA256 = "516938b084725728180d926929a27802d3b327c3b308d6bcb314b38fd56c4827"
TRANSFER_TYPES = {
    0: "Control",
    1: "Isochronous",
    2: "Bulk",
    3: "Interrupt",
}


class DescriptorError(ValueError):
    """Raised when a USB descriptor stream is malformed or inconsistent."""


def parse_descriptors(data: bytes) -> dict:
    if len(data) < 9:
        raise DescriptorError(f"Descriptor is too short: {len(data)} bytes")

    descriptors = []
    interfaces = {}
    current_interface = None
    configuration = None
    offset = 0

    while offset < len(data):
        if len(data) - offset < 2:
            raise DescriptorError(f"Truncated descriptor header at offset 0x{offset:04x}")

        length = data[offset]
        dtype = data[offset + 1]

        if length < 2:
            raise DescriptorError(
                f"Invalid bLength={length} at offset 0x{offset:04x}"
            )
        if offset + length > len(data):
            raise DescriptorError(
                f"Descriptor at 0x{offset:04x} overruns file "
                f"({length} bytes requested, {len(data) - offset} remain)"
            )

        raw = data[offset : offset + length]
        item = {"offset": offset, "length": length, "type": dtype}
        descriptors.append(item)

        if dtype == 0x02:
            if length < 9:
                raise DescriptorError(f"Short configuration descriptor at 0x{offset:04x}")
            if offset != 0:
                raise DescriptorError("Configuration descriptor is not first")
            if configuration is not None:
                raise DescriptorError("More than one configuration descriptor found")
            configuration = {
                "total_length": int.from_bytes(raw[2:4], "little"),
                "interface_count": raw[4],
                "configuration_value": raw[5],
                "attributes": raw[7],
                "max_power_ma": raw[8] * 2,
            }

        elif dtype == 0x04:
            if length < 9:
                raise DescriptorError(f"Short interface descriptor at 0x{offset:04x}")
            number, alternate, endpoint_count = raw[2], raw[3], raw[4]
            key = (number, alternate)
            if key in interfaces:
                raise DescriptorError(
                    f"Duplicate interface {number}, alternate setting {alternate}"
                )
            current_interface = {
                "number": number,
                "alternate": alternate,
                "declared_endpoint_count": endpoint_count,
                "class": raw[5],
                "subclass": raw[6],
                "protocol": raw[7],
                "endpoints": [],
            }
            interfaces[key] = current_interface

        elif dtype == 0x05:
            if length < 7:
                raise DescriptorError(f"Short endpoint descriptor at 0x{offset:04x}")
            if current_interface is None:
                raise DescriptorError(
                    f"Endpoint descriptor without a preceding interface at 0x{offset:04x}"
                )
            address, attributes = raw[2], raw[3]
            raw_packet_size = int.from_bytes(raw[4:6], "little")
            transfer_code = attributes & 0x03
            endpoint = {
                "address": address,
                "direction": "IN" if address & 0x80 else "OUT",
                "number": address & 0x0F,
                "transfer": TRANSFER_TYPES[transfer_code],
                "attributes": attributes,
                "max_packet_size_raw": raw_packet_size,
                "max_packet_size": raw_packet_size & 0x07FF,
                "additional_transactions": (raw_packet_size >> 11) & 0x03,
                "interval": raw[6],
                "offset": offset,
            }
            if any(e["address"] == address for e in current_interface["endpoints"]):
                raise DescriptorError(
                    f"Duplicate endpoint address 0x{address:02x} in interface "
                    f"{current_interface['number']} alternate "
                    f"{current_interface['alternate']}"
                )
            current_interface["endpoints"].append(endpoint)

        offset += length

    if configuration is None:
        raise DescriptorError("No configuration descriptor found")

    if configuration["total_length"] != len(data):
        raise DescriptorError(
            f"wTotalLength is {configuration['total_length']}, "
            f"but file contains {len(data)} bytes"
        )

    interface_numbers = sorted({number for number, _ in interfaces})
    if len(interface_numbers) != configuration["interface_count"]:
        raise DescriptorError(
            f"bNumInterfaces is {configuration['interface_count']}, "
            f"but {len(interface_numbers)} distinct interface numbers were found"
        )

    for (number, alternate), interface in interfaces.items():
        actual = len(interface["endpoints"])
        declared = interface["declared_endpoint_count"]
        if actual != declared:
            raise DescriptorError(
                f"Interface {number} alternate {alternate} declares "
                f"{declared} endpoints but contains {actual}"
            )

    return {
        "configuration": configuration,
        "interfaces": interfaces,
        "interface_numbers": interface_numbers,
        "descriptor_count": len(descriptors),
    }


def describe_endpoint(endpoint: dict) -> str:
    return (
        f'0x{endpoint["address"]:02x} {endpoint["direction"]:<3} '
        f'{endpoint["transfer"]:<11} '
        f'{endpoint["max_packet_size"]} bytes/packet '
        f'(bmAttributes=0x{endpoint["attributes"]:02x}, '
        f'bInterval={endpoint["interval"]})'
    )


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Validate and summarise the Mbox 2 USB configuration descriptor."
    )
    default_path = (
        Path(__file__).resolve().parent.parent
        / "research"
        / "usb"
        / "mbox2_configuration_descriptor.bin"
    )
    parser.add_argument(
        "descriptor",
        nargs="?",
        type=Path,
        default=default_path,
        help=f"descriptor binary (default: {default_path})",
    )
    parser.add_argument(
        "--no-hash-check",
        action="store_true",
        help="skip the canonical SHA-256 check when auditing another capture",
    )
    parser.add_argument(
        "--json",
        action="store_true",
        help="print the parsed report as JSON",
    )
    args = parser.parse_args()

    try:
        data = args.descriptor.read_bytes()
    except OSError as exc:
        print(f"ERROR: cannot read {args.descriptor}: {exc}", file=sys.stderr)
        return 2

    digest = hashlib.sha256(data).hexdigest()

    if not args.no_hash_check:
        if len(data) != EXPECTED_LENGTH:
            print(
                f"ERROR: expected {EXPECTED_LENGTH} bytes, found {len(data)}",
                file=sys.stderr,
            )
            return 2
        if digest != EXPECTED_SHA256:
            print("ERROR: SHA-256 does not match the preserved original capture", file=sys.stderr)
            print(f"Expected: {EXPECTED_SHA256}", file=sys.stderr)
            print(f"Actual:   {digest}", file=sys.stderr)
            print("Use --no-hash-check only for a different descriptor capture.", file=sys.stderr)
            return 2

    try:
        report = parse_descriptors(data)
    except DescriptorError as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 2

    config = report["configuration"]
    interfaces = report["interfaces"]
    report.update(
        {
            "file": str(args.descriptor),
            "byte_length": len(data),
            "sha256": digest,
            "hash_check": "skipped" if args.no_hash_check else "matched",
        }
    )

    if args.json:
        json_report = dict(report)
        json_report["interfaces"] = [
            item for _, item in sorted(interfaces.items())
        ]
        print(json.dumps(json_report, indent=2))
        return 0

    print("Mbox 2 USB configuration descriptor audit")
    print(f"File:             {args.descriptor}")
    print(f"Length:           {len(data)} bytes")
    print(f"SHA-256:          {digest}")
    print(f"Hash check:       {report['hash_check']}")
    print(f"Descriptor count: {report['descriptor_count']}")
    print(f"wTotalLength:     {config['total_length']} bytes")
    print(f"Interfaces:       {config['interface_count']}")
    print(f"Configuration:    {config['configuration_value']}")
    print(f"Max power:        {config['max_power_ma']} mA")
    print()
    print("INTERFACES AND ALTERNATE SETTINGS")

    for number in report["interface_numbers"]:
        settings = sorted(
            (alt, item)
            for (iface, alt), item in interfaces.items()
            if iface == number
        )
        print(f"\nInterface {number}: alternate settings {', '.join(str(a) for a, _ in settings)}")
        for alternate, item in settings:
            print(
                f"  Alt {alternate}: class=0x{item['class']:02x} "
                f"subclass=0x{item['subclass']:02x} "
                f"protocol=0x{item['protocol']:02x}; "
                f"{len(item['endpoints'])} endpoint(s)"
            )
            for endpoint in item["endpoints"]:
                print(f"    {describe_endpoint(endpoint)}")

    print("\nRESULT: PASS — descriptor structure and integrity checks succeeded.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
