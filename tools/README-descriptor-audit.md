# Mbox 2 USB descriptor audit utility

This is a read-only parser for a **previously saved** USB configuration-descriptor blob. It is intended to make descriptor reconciliation repeatable when the MacBook is available again.

It does not enumerate USB devices, open interfaces, send control transfers, change alternate settings, reset the device, or capture traffic.

## Run

```bash
python3 tools/mbox2_descriptor_audit.py /path/to/configuration-descriptors.bin --check-mbox-reference
python3 -m unittest discover -s tools/tests -v
```

Use `--json` for machine-readable output.

## Reference comparison

The optional reference check compares the saved descriptor with the Linux Mbox 2 quirk's tentative mapping:

- interface 2, alternate setting 2, endpoint `0x03` OUT (playback);
- interface 4, alternate setting 2, endpoint `0x85` IN (capture).

A match means only that the supplied descriptor contains those values. It does not prove the original Mavericks driver's runtime selection or modern macOS interface ownership. Packet size, interval, sample format, feedback and routing must be assessed separately.

The original proprietary driver binary must remain in the private archive; do not add it or derived proprietary disassembly dumps to this public source repository.
