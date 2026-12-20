# Mbox 2 project direction audit — 21 December 2026

**Scope:** GitHub-only review of the current integrated-replacement branch, companion application, ownership research, and firmware fallback. No Mbox hardware was accessed. No USB requests, configuration changes, resets, interface opens, firmware writes, or other hardware operations were performed.

## Executive summary

The project has made substantial progress in reverse-engineering and in the hardware-independent audio protocol core. It has not yet reached a functioning modern macOS driver. The critical gap remains USB ownership and device readiness; the current branch contains no completed USB audio daemon, shared-memory runtime, or AudioServerPlugIn implementation.

The recommended direction is:

1. Keep building toward a real user-space USB service, shared-memory audio transport, and CoreAudio HAL.
2. Investigate the interface-6 endpoint-zero control path first because it may initialise the device while Apple's audio service retains the streaming interfaces.
3. Keep the no-match configuration handoff as a separate, direct-USB hypothesis. It is not proven on this Mbox.
4. Continue stock 1.43 and custom-firmware analysis as a secondary track, without flashing.
5. Redesign the companion app so ordinary device status and preferences are separate from engineering diagnostics.
6. Consolidate evidence and retire stale experiments from the active roadmap without deleting unique historical research.

## 1. Repository and implementation status

### Current branch and PR

- Working design branch: `design/mbox2-integrated-replacement`.
- PR #43 remains open and draft: https://github.com/Jezzagitnz/mbox2-resurrection/pull/43
- PR #43 contains 69 changed files and a large body of protocol and research work. Its description correctly states that it is not a functioning USB engine or HAL driver.
- The full project CMake suite is not recorded as having run. The PR description reports selected standalone C/C++ and Swift tests passing in local harnesses; these results should not be described as a full integration build.
- This audit is on a separate review branch and does not merge or alter PR #43.

### What is worth keeping

The current protocol core is useful and should be treated as the foundation, not rewritten:

- packed signed 24-bit big-endian codec;
- 10.14 feedback decoding and 10.16 scheduling representation;
- four-frame asynchronous playback packet planning;
- capture-pair buffering and common sample-frame alignment;
- absolute-sample-time playback ring;
- request-pool lifecycle and feedback-stability model;
- engine-health contract separating stream publication from actual audio progress;
- default alt-3 endpoint and interface topology derived from the original driver.

The original driver remains the authoritative source for the standard Mbox 2's four-input/two-output target. The two capture paths must remain present; the Linux/MboxDIY two-channel shortcut is not the project target.

### What is still missing

The branch tree currently has no completed implementation of:

- a long-running USB audio daemon/process;
- the actual asynchronous isochronous submission/completion path wired to the protocol models;
- a running shared-memory ring between the USB service and HAL;
- the AudioServerPlugIn itself;
- installation, launch, recovery, and release packaging for that driver stack.

The existing `transport_abi.h` and research contracts are not yet a working inter-process audio transport. The USB packed-24 representation and the proposed HAL/shared-memory sample representation still need a defined, tested conversion boundary.

**Implementation recommendation:** pause the addition of further standalone protocol models. Once the ownership gate is resolved, wire the existing models into one vertical slice: one capture endpoint, one playback endpoint, transfer completion, shared-memory exchange, and CoreAudio callbacks. Then expand to the second capture pair and full four-in/two-out operation.

## 2. Ownership investigation — prioritised routes

There is no evidence that two independent clients can simultaneously open the same Mbox audio interface. Ordinary exclusive-open failure remains a hard stop. Do not treat a different API wrapper as a way around that exclusivity.

### Route A — interface 6 endpoint-zero control request

**Priority: first; least disruptive. Status: implemented as a manual diagnostic, hardware result not established in this review.**

The app's USB service now has a distinct method that uses its already-open interface-6 handle and `ControlRequestTO` on pipe zero. This is materially different from opening the parent USB device. It sends the original Mavericks device-recipient request:

- `bmRequestType=0xC0`
- `bRequest=0x85`
- `wValue=1`
- `wIndex=1`
- `wLength=1`

This route may allow the Mbox readiness request while leaving Apple's ownership of interfaces 2, 4 and 5 untouched. It does not provide access to their isochronous endpoints.

The request is already exposed as a manual, confirmation-gated diagnostic in the companion app. It must not run automatically, poll, reset, change configuration, or trigger follow-up requests. A response of `0x01` is the original driver's retry condition, not proof of readiness.

If the user later approves a hardware test, perform only the explicitly described one-shot operation after a fresh read-only ownership/CoreAudio baseline. Do not interpret a build or source implementation as a hardware result.

### Route B — ordinary no-match configuration handoff

**Priority: second; direct-USB engine route. Status: plausible API sequence, unproven on the Mbox.**

Apple's public IOUSBHost configuration API offers a `matchInterfaces=false` option. Public IOKit registry iterators can enumerate child entries, including entries not returned by registered-service matching. Independent macOS code demonstrates ordinary parent and child IOUSBHost objects with options NONE, direct child enumeration, pipe lookup, and isochronous transfers.

The proposed handoff is:

1. Create an ordinary parent IOUSBHostDevice client with options NONE.
2. In a separately approved hardware phase, select configuration 1 with interface matching disabled.
3. Enumerate direct IOService-plane child interfaces.
4. Attempt ordinary IOUSBHostInterface clients with options NONE.
5. Stop immediately on any exclusive-access or other error.

This is a controlled teardown and handoff, not simultaneous sharing. The configuration operation terminates the old child interface services. The key unknown is whether it succeeds while Apple's USB audio service currently owns the Mbox interfaces, and whether the replacement child services can then be opened ordinarily.

The independent sing-usbip implementation is a useful IOUSBHost/isochronous reference, but its normal macOS configuration path uses matching enabled. It does not prove the Mbox no-match handoff. Lighter is a separate reference only; its seize path remains excluded.

### Routes to park or reject

- **Endpoint Security IOKit-open mediation:** technically interesting as a pre-attachment gate, but requires Apple's restricted Endpoint Security entitlement and user approval. It cannot inspect or take over an already-open USB stream. It is not a practical current route under the project's no-paid-membership/no-privileged-system-extension constraints.
- **InhibitAudioClassDriver / codeless dext:** Apple documents it, but it requires a dext and conflicts with the current no-dext rule. Keep only as a recorded option if project constraints ever change.
- **USB host-to-gadget bridge:** rejected as the normal fallback because it adds separate hardware and defeats the direct-to-laptop requirement.
- **Any seize/capture, usbaudiod termination, privileged helper, SIP reduction, kernel extension, or DriverKit extension:** excluded. No automatic fallback is permitted.

### Native Apple USB Audio path

Keep this as an independent test of whether device readiness can be corrected while Apple retains the interfaces. The default internal-clock alt-3 descriptor graph appears coherent: asynchronous playback with explicit feedback, plus two synchronous capture streams with matching formats and a common sample timeline in the original engine.

Apple's TN3190 warns that ADC1 clock inference can be ambiguous, but the latest static clock-topology assessment makes this a weaker explanation for the default internal-clock profile than previously thought. The more concrete mismatch is that the original driver performs Mbox-specific startup before creating audio engines, while Apple's generic class driver has no knowledge of that vendor-specific readiness sequence.

The descriptor audit also records a playback endpoint-control declaration that differs from the original driver's sample-rate request behaviour. Keep this as a targeted static question, not a proven root cause.

## 3. Firmware track — secondary, static analysis only

### Stock firmware 1.43

A public source identifies the official Intel updater image as:

https://akmedia.digidesign.com/support/compressed/Mbox2firmware_v143_Intel_33123.dmg

A community report also points to an extracted `firmware.bin`. Reports describe successful updates on some units, but the same discussion contains failed updates and a bricked-device report. This is evidence that an image exists, not evidence that updating this particular unit is safe or that 1.43 fixes macOS stream publication.

Next research steps, with no hardware involvement:

1. Obtain the official updater image and extracted firmware payload.
2. Record cryptographic hashes, sizes, container structure, and provenance.
3. Check for the TI TUSB3200 EEPROM header, payload length, checksum, and 8052 application code.
4. Compare the 1.43 payload with any recoverable older image and the known USB descriptor evidence.
5. Search for boot, readiness, descriptor, endpoint, codec, and clock initialisation routines.
6. Establish whether the USB descriptors and endpoint configuration are firmware-controlled.

Do not flash or attempt a firmware update as part of this work.

### Custom firmware feasibility

The reported TUSB3200C and 24LC64 identification remains unverified on the exact board revision. TI's TUSB3200 documentation makes a firmware-controlled UAC1 implementation plausible in principle, but the limited application RAM and unknown board wiring are substantial constraints.

The Mbox 2 Mini open-firmware project is a reference for the TUSB3200 family, not a porting base. Its current 16-bit capture limitation is unacceptable for this project. The original full-size Mbox 2 driver provides evidence for packed 24-bit capture on both input pairs; any replacement must preserve and prove that behaviour.

Custom firmware should remain a fallback investigation until:
- the stock 1.43 image has been statically analysed;
- the exact controller and EEPROM are board-verified;
- the original four-channel codec/DMA mapping is understood;
- a complete, independently verified recovery method exists.

No firmware write, EEPROM access, soldering, or hardware modification is authorised by this audit.

## 4. Companion application audit and direction

### Current state

The current `ContentView` places the following in the main window:

- hardware/connection panel;
- sample-rate and bit-depth preview controls;
- clock-source and S/PDIF-lock preview;
- device diagnostics;
- original and Linux handshake probes;
- parent-device access test;
- audio-interface open test;
- interface-6 pipe inspection and bulk-read test.

This is useful as an engineering bench, but it is not yet a clean everyday application.

Two presentation issues need correction before the controls become user-facing:

- The bit-depth picker offers 16-bit and 24-bit even though the project requires genuine 24-bit capture. The normal UI should not suggest 16-bit-only operation is an acceptable mode.
- Driver state and S/PDIF lock are currently placeholders or static states, not verified runtime information. The app must not display a green/ready state unless it is backed by actual driver/stream health evidence.

The sample-rate, bit-depth, and clock controls explicitly say they are preview-only. They must remain non-operative until the driver supports the corresponding settings.

### Proposed normal application

**Overview**
- Device identity and connection state.
- Driver availability and actual audio-ready state, separately.
- Clear input/output availability and channel count.
- Sample rate and buffer size only when reported by the running driver.

**Audio**
- Four named inputs and two outputs.
- 24-bit capture as the required capability.
- 44.1/48 kHz selection only when implemented and verified.
- Clock source and S/PDIF lock status only when real device telemetry exists.

**Preferences**
- Startup behaviour, notifications, and supported audio preferences.
- No direct USB diagnostic requests in ordinary settings.

**Diagnostics**
- A separate menu/window, not part of the main screen.
- USB ownership snapshots, descriptor/pipe inspection, one-shot handshakes, lifecycle logs, transport tests, and diagnostic export.
- Clearly label each action as read-only or hardware-changing and require confirmation for the latter.

For the final release, engineering-only controls should be excluded from the release build or placed behind a deliberate developer build configuration. A small support-diagnostics export can remain if it is non-invasive and does not expose raw USB controls.

The USB service, CoreAudio HAL, and UI should remain separate responsibilities. The app should report and configure the driver; it should not become the audio transport process.

## 5. Research and repository cleanup

### Keep active

- Original Mavericks driver startup, handshake, stream, and clock reconstruction.
- Preserved descriptor analysis and original 4-in/2-out mapping.
- Interface-6 control request path.
- No-match IOUSBHost handoff hypothesis.
- Line 6 daemon/HAL/shared-memory architecture lessons, excluding its seize-based USB opening.
- Eleven Rack timing/ring ideas where they genuinely fit the Mbox's full-speed protocol.
- Static firmware 1.43 and TUSB3200C feasibility research.

### Keep as reference, but stop expanding without a new question

- MboxDIY: protocol comparison and validation only; do not force it into the implementation.
- Lighter: separate reference; its seize mechanism is excluded.
- DriverKit and kernel-extension work: historical platform research only, not active implementation routes.
- USB bridge: rejected project direction.
- Old interface-inventory and repeated no-stream checks: retain evidence, do not repeat without a new hypothesis.

### Specific cleanup candidates

1. Several `*.before-*` source snapshots are committed beside live Swift files. Git history already preserves revisions; after checking that no scripts rely on them, remove them from the active source tree or move them into a clearly labelled archive.
2. The large progress RTF and overlapping session/roadmap documents should be treated as historical records, not competing sources of current status.
3. The roadmap still has an old 23 November status heading and describes an Eleven Rack-style implementation as the sole route. Update it to reflect the integrated Line 6-inspired process separation and the current ownership/firmware priorities.
4. Keep the MboxDIY submodule and validation tools isolated as optional research. Do not make them a build dependency.
5. Historical DriverKit and MboxDIY branches should not be deleted until their unique commits and evidence are compared with the active branch. Archive or close them only after that audit.
6. **Descriptor-fixture inconsistency:** the 646-byte `research/usb/mbox2_configuration_descriptor.bin` exists on `driverkit-foundation`, but it is absent from the current integrated-replacement branch tree even though current research notes cite it as a preserved fixture. Promote the exact blob into the active branch with its existing SHA-256 and provenance before relying on reproducible descriptor tests.

## 6. Recommended next passes

1. Finish the source-level audit of the interface-6 control request implementation and its bridge wrapper. Keep it one-shot and manual.
2. Continue static research into the original readiness transition and Apple's USB Audio startup timing. Do not invent an unsupported user-space “re-probe” API.
3. Keep the no-match handoff as the next direct-USB feasibility gate, but defer its configuration-changing test until the user is present and separately approves it.
4. Build the companion-app information architecture around a normal Overview/Audio/Preferences experience and a separate Diagnostics area. Do not yet make preview controls appear functional.
5. Obtain and statically inspect the public 1.43 firmware image; compare its container and code structure without flashing.
6. Reconcile README, roadmap, branch references, descriptor fixture, and old snapshots. Preserve unique evidence before pruning.

## Overall viability

**Still viable, with a hard ownership gate.**

The Mbox-specific audio protocol and full-duplex design are sufficiently understood to justify implementation. The project does not yet have proof of a supported path to the streaming interfaces while Apple owns them. The interface-6 readiness request is the least disruptive route to test; the no-match configuration handoff is the most promising direct-USB ownership hypothesis. Firmware analysis is a credible secondary route, but custom firmware is not yet a practical implementation plan.

No hardware operations were performed in this review.
