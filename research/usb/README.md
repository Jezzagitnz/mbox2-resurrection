# Mbox 2 USB configuration descriptor

Original USB configuration descriptor recovered from the November 19, 2026 capture.

- USB vendor ID: 0x0dba
- USB product ID: 0x3000
- Descriptor request: GET_DESCRIPTOR (configuration)
- Requested length: 646 bytes
- Verified length: 646 bytes
- SHA-256: 516938b084725728180d926929a27802d3b327c3b308d6bcb314b38fd56c4827

The binary is preserved unchanged. Its SHA-256 matches the verified original capture.

## Repeatable audit

From the repository root, run:

```sh
python3 tools/mbox2_descriptor_audit.py
```

The audit checks the canonical 646-byte length and SHA-256, walks the complete descriptor stream, and validates descriptor boundaries, the configuration's total length, the distinct interface count, and each alternate setting's declared endpoint count. It reports every interface alternate setting and endpoint.

For machine-readable output:

```sh
python3 tools/mbox2_descriptor_audit.py --json
```

To inspect a different descriptor capture without applying this fixture's pinned hash and length checks:

```sh
python3 tools/mbox2_descriptor_audit.py path/to/other_descriptor.bin --no-hash-check
```

The canonical descriptor contains seven interface numbers (0–6). Interface 6 has three endpoints on alternate setting 0:

| Address | Direction | Transfer type | Maximum packet |
|---|---|---|---:|
| `0x81` | IN | Interrupt | 16 bytes |
| `0x82` | OUT | Bulk | 16 bytes |
| `0x02` | OUT | Bulk | 16 bytes |

These are descriptor-level facts. The descriptor does not identify the vendor protocol carried by those endpoints or establish which endpoint carries a particular command or response.
