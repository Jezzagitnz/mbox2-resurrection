# Alt-3 endpoint descriptor evidence gap — 15 December 2026

## Finding

The original driver's default standard-Mbox-2 configuration is alt 3 on enabled interfaces 2, 4 and 5. The original binary does **not** hard-code the endpoint address used by the sample-rate request in the `kAltInfo` table. After the selected alternate is applied, the interface subclass obtains the active `IOUSBPipe` object from `IOUSBInterface`; the sample-rate setter then reads the pipe's endpoint descriptor and uses its `bEndpointAddress` as `wIndex`.

Therefore, the exact endpoint address for the original driver's default alt-3 path cannot be derived safely from the static `kAltInfo` table alone.

## What is known

- The 9-byte configuration-descriptor header captured in the earlier session reports `wTotalLength=646` (`0x0286`).
- The full 646-byte raw descriptor is not present in the current GitHub project tree. The repository contains the descriptor parser and synthetic tests, but no complete captured descriptor blob.
- The private Library material retrieved for this review contains the 9-byte header and references to earlier descriptor analysis, but not the complete raw 646-byte data.
- The Linux quirk source for VID/PID `0x0dba:0x3000` hard-codes:
  - interface 2, alt 2, endpoint `0x03` OUT;
  - interface 4, alt 2, endpoint `0x85` IN;
  - interface 5 ignored by that quirk;
  - interface 6 handled as MIDI.
- Those Linux endpoint facts are for alt 2. They must not be copied into the original driver's default alt-3 path without descriptor evidence.

Linux source reference:
https://kernel.googlesource.com/pub/scm/linux/kernel/git/torvalds/linux/%2B/b09891598557a0ef408d9a7605e72ed3c67c8c15/sound/usb/quirks-table.h

## Why the descriptor is required

The original wrapper obtains the pipe after applying the selected alternate. The endpoint address is then read from the actual pipe descriptor and inserted into the endpoint sample-rate `SET_CUR` request's `wIndex`.

The `kAltInfo` records describe the driver-side interface profile (alternate, interface type/endian, sample rate and associated metadata); they do not provide a reliable literal endpoint address for alt 3. The endpoint address is a property of the device's selected alternate descriptor.

## Next safe step

When the earlier USB session-identity issue is understood and the user separately approves a specific read-only capture, obtain the complete configuration descriptor from the already-enumerated device (or from a saved IORegistry/descriptor capture if available), then run the existing `tools/mbox2_descriptor_audit.py` against it. The capture must include every interface and alternate setting, not just the 9-byte configuration header.

Until that evidence exists:
- do not assume alt-2 endpoint addresses apply to alt 3;
- do not send an endpoint `SET_CUR` using guessed `wIndex`;
- do not change alternate settings, reset/re-enumerate, stop `usbaudiod`, seize interfaces, or alter SIP/security.

This is an evidence gap, not a reason to guess.
