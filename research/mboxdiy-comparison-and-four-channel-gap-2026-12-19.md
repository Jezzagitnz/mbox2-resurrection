# MboxDIY comparison: what it proves and what it does not

Date: 2026-12-19

## Executive finding

MboxDIY is a useful working reference for a modern macOS AudioServerPlugIn and the Mbox 2's low-level isochronous audio protocol. It is not a solution for this project's ownership constraints or full channel-count target.

Source reviewed: https://github.com/simonwjc/mbox2-macos-driver/tree/0d34c7b883e0ecb6caa07e8a72902b5866c594e4

## What MboxDIY demonstrates

- A user-space AudioServerPlugIn can publish a CoreAudio device and move actual USB audio for Mbox 2 on modern macOS.
- It uses IOUSBLib interfaces and asynchronous isochronous transfers.
- Its USB payload is packed 24-bit big-endian stereo at 48 kHz. The CoreAudio-facing stream format is 32-bit float; that is a host-side conversion, not a 32-bit USB format.
- Its implementation includes a capture ring buffer, playback ring buffer, USB bus-frame-based timing, asynchronous transfer queues, and a CoreAudio zero-timestamp clock model.
- It sends the Linux-style 18-byte vendor status request C0/85 (value 1, index 0) and treats response byte 0 == 2 as READY.
- It uses interface 4 alternate setting 2 for capture and interface 2 alternate setting 2 for playback.

## Why it is not our solution

1. **Ownership conflict:** MboxDIY explicitly calls SetConfiguration(1) to recreate interfaces, then tries to open interfaces 4 and 2. If usbaudiod owns them, its helper sends SIGTERM to usbaudiod (up to three times) so the driver can take the interfaces. This is a daemon-restart/takeover strategy, not coexistence with Apple's ownership.
2. **Channel count:** MboxDIY publishes two input channels and two output channels. Its capture transport reads only interface 4 / endpoint 0x85. It does not implement interface 5 / endpoint 0x86 as a second capture stream.
3. **Fixed format:** The implementation is fixed at 48 kHz and 24-bit packed USB audio. Its 32-bit float CoreAudio format does not mean 32-bit USB transport.
4. **Different readiness sequence:** It uses the Linux-style 18-byte C0/85 request with wIndex 0 and response state 2. Do not confuse this with the original Digidesign driver's one-byte C0/85 handshake using wIndex 1. These are distinct protocol observations and must not be substituted for one another.
5. **Configuration/alternate-setting side effects:** It changes the USB configuration and alternate settings. These are state-changing operations and are not a read-only diagnostic.

## What we can reuse conceptually

- AudioServerPlugIn object/property model and separate input/output stream objects.
- 24-bit big-endian PCM conversion to/from CoreAudio float.
- Isochronous transfer queue design and completion handling.
- USB bus frame number / host time mapping and timestamp discipline.
- Ring-buffer boundary between USB real-time worker and CoreAudio IO cycle.
- Reconnect and teardown patterns, subject to review and correction.

These are reference patterns, not code to copy blindly. In particular, the clocking, timestamp and transfer scheduling need independent validation against the Mbox 2's feedback endpoint and both capture interfaces.

## Implication for the four-input target

The Linux quirk profile for VID/PID 0dba:3000 describes playback on interface 2 and capture on interface 4, while ignoring interface 5. MboxDIY follows that two-channel profile. The original Digidesign driver evidence in this repository instead creates audio engines for interfaces 4 and 5. This supports treating interface 5 as a separate, still-unimplemented capture path rather than concluding that the Mbox cannot expose four capture channels.

A complete 4-in/2-out implementation must establish:
- how interface 5 / endpoint 0x86 is configured and started;
- whether it is independently clocked or synchronized to interface 4;
- how its samples are aligned with interface 4 in a single four-channel CoreAudio input stream (or a documented pair of streams);
- whether both capture interfaces can be opened under the project's permitted ownership model.

## Project decision

Do not adopt MboxDIY's usbaudiod termination, USB configuration reset, or interface takeover as the project path. Keep the current no-seize/no-DriverKit/no-dext constraints. Use MboxDIY as a reference for AudioServerPlugIn and isochronous transport engineering only, while continuing to investigate the interface-6 control route and whether Apple can be made to publish streams without taking audio-interface ownership.
