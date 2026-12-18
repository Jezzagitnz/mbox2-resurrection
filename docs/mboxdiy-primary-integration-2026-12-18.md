# MboxDIY primary integration plan — 18 December 2026

## Decision

The upstream MboxDIY AudioServerPlugIn is the primary implementation foundation for the original full-size Digidesign Mbox 2 (USB VID 0x0dba, PID 0x3000).

Pinned upstream source:
- Repository: https://github.com/simonwjc/mbox2-macos-driver
- Commit: 0d34c7b883e0ecb6caa07e8a72902b5866c594e4
- Main implementation: `MboxDIY.c`
- Upstream licence: MIT (retain the upstream copyright and licence notice in every redistributed derivative).

This project will adapt and extend MboxDIY. It will not replace it with a competing AudioServerPlugIn, a new audio-engine architecture, or a standalone diagnostic claimant used as the production driver.

## What we are retaining

MboxDIY already supplies the hard-to-recreate macOS audio foundation:

- AudioServerPlugIn factory, device and stream property implementation.
- Core Audio input and output callbacks.
- USB isochronous capture and playback scheduling.
- USB bus-frame-based sample clock and zero-timestamp handling.
- Packed 24-bit big-endian USB sample conversion.
- Float audio rings between USB transfers and Core Audio.
- Reconnect loop and asynchronous transfer teardown.

The upstream implementation is a working two-input/two-output design. Its current capture path is interface 4, alternate setting 2, endpoint 0x85. Playback is interface 2, alternate setting 2, endpoint 0x03. The source currently declares one stereo input stream and one stereo output stream.

## Hardware evidence that informs the extension

The standard full-size Mbox 2 configuration descriptor is preserved in `research/usb/mbox2_configuration_descriptor.bin` (646 bytes; SHA-256 `516938b084725728180d926929a27802d3b327c3b308d6bcb314b38fd56c4827`).

The descriptor and the legacy Digidesign driver evidence identify the relevant audio interfaces:
- Interface 2: playback, endpoint 0x03.
- Interface 3: alternate playback mode; not part of the first MboxDIY integration.
- Interface 4: capture pair, endpoint 0x85.
- Interface 5: second capture pair, endpoint 0x86.

The target remains four capture channels (two analogue plus two S/PDIF) and two playback channels. 24-bit capture is mandatory. MboxDIY's existing 24-bit USB conversion is the basis for both capture pairs. S/PDIF clock selection and MIDI remain later work; the second capture pair must not be silently omitted from the four-input target.

## Findings from the pinned MboxDIY startup path

The current `usb_start()` sequence is:

1. Find the Mbox 2 and call `USBDeviceOpen`.
2. Poll vendor request `0xC0/0x85`, value 1, index 0, length 18, looking for response byte 0x02.
3. Call `SetConfiguration(1)`.
4. Attempt ordinary opens of capture interface 4 and playback interface 2.
5. If capture reports exclusive access, poll IORegistry and retry after the owner releases it.
6. Select alternate setting 2, locate endpoints, send 48 kHz endpoint sample-rate requests, and start asynchronous isochronous transfers.

Important issues to resolve before enabling this path on the target Mac:

- The boot request's IOReturn is not used to decide whether a response is valid; the current loop can continue after twelve unsuccessful polls and logs that it is continuing without READY. The integrated driver must distinguish READY, a documented non-ready response, transfer failure, and timeout. It must not start streaming after an unverified boot state.
- The code does not require `USBDeviceOpen` to have succeeded before attempting the control request; this must become a hard gate.
- `SetConfiguration(1)` is a state-changing reset/reconfiguration step. It must be treated as an explicit phase boundary: discard old interface objects, reacquire fresh interface services/objects after reconfiguration, and verify the resulting configuration before opening interfaces.
- The ordinary interface-open loop does not first use the exact fresh-object/IORegistry ownership discipline now demonstrated by our handover test.
- The usbaudiod wait path has an unbounded wait when capture never becomes available. The integrated path must use a bounded retry/deadline and a clean recovery result.
- The upstream helper/installer restarts Apple's `usbaudiod` service. The successful project diagnostic has now demonstrated one controlled SIGTERM handover and launchd restoration, but that diagnostic is not itself proof of a production-safe ownership lifecycle. Keep the tested logic isolated, bounded, target-device-specific, auditable, and explicit about the brief impact on other USB audio devices. Do not use `USBInterfaceOpenSeize`, disable SIP, unload/disable Apple's service, or introduce a seize fallback.
- Failure paths in `usb_start()` must release any partially opened interface/device handles and asynchronous resources before retrying.

The Linux-derived 18-byte boot-status request is not the same transaction as the legacy Digidesign one-byte handshake (which uses index 1 and length 1). Keep these protocols distinct; do not combine them by assumption. MboxDIY's pinned implementation follows the Linux request and is the starting baseline.

## Four-input implementation shape

First preserve the upstream two-input/two-output path and make its startup and ownership lifecycle reliable. Then add interface 5 capture as a second independent stereo capture path:

- Open interface 5 using a fresh interface service/object and ordinary `USBInterfaceOpen`.
- Select its descriptor-verified capture alternate setting and locate endpoint 0x86; do not infer endpoint or packet details from another Mbox model.
- Give the second capture path its own isochronous transfer buffers, callback state, event source, and teardown.
- Keep both capture paths on the same USB bus-frame/sample-time mapping. Do not advance the published input write position until data for the corresponding time range from both capture pairs is available; define explicit underrun/discontinuity handling.
- Expose four capture channels to Core Audio. Prefer two stereo input streams (analogue pair and S/PDIF pair) if that is the cleanest AudioServerPlugIn representation; otherwise document and test a single four-channel stream. In either case, report correct channel counts, starting channels, formats, and stream scopes consistently across every property callback.
- Retain two-channel playback on interface 2. Do not activate interface 3 unless later protocol evidence demonstrates it is required.
- Keep the USB wire format 24-bit packed big-endian and the Core Audio client format explicit (the upstream code currently converts USB 24-bit samples to 32-bit float for HAL).

The two-pair capture extension is not complete merely because the second interface opens. It must be synchronised, published as four input channels, and proven by distinct analogue and S/PDIF capture tests.

## Work sequence and acceptance gates

### Gate A — source and licensing baseline (offline)

- Import the pinned MboxDIY source and its required build/metadata files into a clearly attributed upstream subtree or equivalent integration directory.
- Preserve the MIT licence and upstream copyright notices. Keep project-authored changes clearly identifiable.
- Record exact upstream commit and local patch set.
- Reconcile the upstream build/install scripts with this repository's build system. Do not run an installer or restart Core Audio during this stage.

### Gate B — startup/ownership integration (offline first)

- Replace the upstream open/retry logic with a small MboxDIY-native ownership helper that uses fresh interface objects and checks direct IORegistry ownership before each ordinary open.
- Preserve MboxDIY's protocol and audio-engine structure.
- Make boot READY and device-open results explicit hard gates.
- Handle configuration changes by reacquiring interfaces.
- Bound all retries and clean up all partial state.
- Keep daemon handover opt-in and separately documented. Do not silently signal system services during driver startup until the lifecycle and operational impact have been reviewed.

### Gate C — compile and static verification

- Build the AudioServerPlugIn and helper for Apple Silicon using the target Mac's installed SDK.
- Run syntax/static checks and offline tests for request parsing, state transitions, retry deadlines, ring indexing, and two-capture-path frame synchronisation.
- Review every USB request and every state-changing call in the startup path.
- No hardware operation is part of this gate.

### Gate D — controlled hardware validation

Only after Gates A–C pass, propose one explicit hardware test at a time with a prominent connection warning and a plain-English explanation of all USB requests, configuration changes, interface opens, service handover and possible disruption. Do not assume user approval for a later test from approval of an earlier one.

Success milestones remain separate:
1. Device boot reaches a verified READY state.
2. Both capture interfaces and playback interface open ordinarily.
3. Both capture paths and playback endpoints stream correctly.
4. Core Audio exposes four inputs and two outputs.
5. Real analogue and S/PDIF capture plus playback are verified.
6. LUNA is tested only after Core Audio audio I/O is stable.

## Explicit non-goals

- No parallel replacement driver or new architecture.
- No DriverKit or kernel extension.
- No SIP reduction or Recovery-mode security change.
- No `USBInterfaceOpenSeize`, forced capture, or seize fallback.
- No firmware flashing or update.
- No Mini/Micro/Pro support in this initial target.
- No claim of working audio until real playback and capture have been recorded and verified.

## Current evidence boundary

The recent controlled handover result `BOTH_INTERFACES_OPENED` proves that ordinary interface 2 and interface 4 opens can succeed after a single verified `usbaudiod` SIGTERM and that launchd restores the daemon. It does not prove MboxDIY boot, configuration, alternate settings, endpoint transfers, four-channel capture, Core Audio streams, or audible I/O.

The next implementation change belongs inside the MboxDIY foundation, not in another standalone claimant.


## First integration patch — offline source only

The branch now contains an adapted MboxDIY source at `src/mboxdiy/MboxDIY.c`, while `vendor/mboxdiy-upstream/MboxDIY.c` remains an unchanged copy of the pinned upstream file.

The first patch:
- Requires ordinary `USBDeviceOpen` to succeed before sending the Linux-derived boot request.
- Requires a successful control transfer with READY response byte `0x02` before continuing.
- Requires `SetConfiguration(1)` to succeed.
- Checks the current `usbaudiod` child ownership before each ordinary interface-open attempt, while reacquiring fresh interface objects on retries.
- Bounds the post-handover ownership wait to five seconds.
- Requires both capture interface 4 and playback interface 2, and successful playback endpoint setup, before reporting duplex streaming.
- Tracks whether the USB device was actually opened so partial-startup cleanup does not close an unopened device.

This is deliberate startup hardening, not proof that the sequence works on the physical Mbox. It does not add a service signal, install anything, or perform hardware I/O. The source must compile on the target Mac before any hardware test. Four-channel capture through interface 5 remains the next implementation milestone after the two-channel MboxDIY baseline is built and validated.
