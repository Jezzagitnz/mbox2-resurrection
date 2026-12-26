# mBox 2 Resurrection

**An open-source effort to bring the original Digidesign mBox 2 USB audio interface back to life on modern macOS.**

**Project status: Consolidated driver foundation in review; physical Core Audio stream publication and USB ownership remain unresolved; no working audio driver yet.**

## About the project

The original Digidesign mBox 2 was a USB audio interface designed for an earlier generation of Mac and Windows systems. Its original drivers are no longer suitable for modern macOS, leaving otherwise functional hardware difficult to use.

This project investigates the hardware and its communication protocols, studies the original driver architecture, and develops a modern macOS solution for Apple Silicon.

## Hardware scope

The initial target is the **original full-size USB Digidesign Mbox 2** (USB VID `0x0dba`, PID `0x3000`).

The Mbox 2 Mini, Mbox 2 Pro, Mbox 2 Micro and other family products are not assumed to share the same hardware or protocol. They are outside the initial implementation scope.

## Current status — 25 December 2026

The project is consolidating its **non-seizing user-space USB service, shared-memory audio transport and CoreAudio AudioServerPlugIn foundations** into one implementation line. This is an engineering foundation, not yet a working driver.

### What is established

- The target is the original full-size Mbox 2 (VID `0x0dba`, PID `0x3000`).
- macOS enumerates the physical device and displays it in Audio MIDI Setup, but it currently has zero published audio channels/usable streams.
- The canonical 646-byte USB configuration descriptor is preserved at `research/usb/mbox2_configuration_descriptor.bin`.
- Ordinary non-seizing access to interface 6 has been demonstrated. The original one-byte readiness request through that interface is a proposed, unperformed hardware experiment.
- The original driver startup sequence, USB topology and default audio profile have been statically analysed.
- The protocol layer has tested shared-memory layout, clock snapshots, packed-S24/float32 conversion, USB packet/ring adapters and HAL buffer bridge primitives.
- The companion app has separate Overview, Audio, Preferences and Diagnostics areas. The physical Core Audio stream-publication inventory is a read-only diagnostic.

### What is not yet working

- The physical Mbox still has no usable Core Audio stream/channel publication on the modern Mac.
- Apple's USB interface ownership/readiness hurdle is unresolved.
- No completed long-running USB audio transport is connected end-to-end to the shared-memory/HAL path.
- No working AudioServerPlugIn, four-input/two-output device, genuine 24-bit capture, playback or DAW operation has been demonstrated.
- The Mach memory-entry/XPC prototype is not yet integrated into the HAL lifecycle.
- No hardware test was performed during the current consolidation.

### Priorities

1. Diagnose the already-enumerated physical Mbox's missing Core Audio streams. Do not repeat basic device discovery.
2. Continue the ordinary, non-displacing interface-6 readiness investigation; the one-shot request remains manual and requires the user's explicit approval before hardware execution.
3. Wire the asynchronous USB completion path into the tested packed-S24 rings and shared-memory transport, then integrate the sandbox-compatible Mach memory-entry handoff.
4. Preserve genuine 24-bit capture as a mandatory acceptance requirement; 16-bit-only capture is not sufficient.
5. Keep firmware work to small, static fallback feasibility research. No firmware flashing or EEPROM access is authorised.
6. Keep DriverKit/dext, privileged helpers, SIP reduction, forced USB takeover and Apple-service termination out of the active implementation plan.

**Not demonstrated:** successful firmware readiness, physical Core Audio stream publication, operational USB audio, live HAL I/O or DAW operation.

## Security and system-integrity requirements

The primary development Mac must retain **System Integrity Protection (SIP) and normal Startup Security at all times**.

This project will not require or recommend:
- Disabling or reducing SIP.
- Reduced Security or Recovery-mode security changes.
- Kernel extensions or root-only USB access.
- Forced USB device capture, device-seize fallbacks, or terminating Apple's existing USB audio clients to take ownership.

Any USB access experiment must use ordinary, non-forcing access. If macOS denies access because an interface is already owned, the experiment stops. It must not escalate to capture or security reduction.

A build or local experiment is not automatically safe to install. Signing, notarisation, permissions and installation requirements must be assessed and documented before asking users to run software.

## Project documentation

### Project planning

- [Project goals](docs/project-goals.md) — intended hardware, functional aims and non-negotiable development principles.
- [Development roadmap](docs/development-roadmap.md) — current priorities, ownership gates, firmware fallback and staged implementation plan.
- [Implementation foundation — 21 November 2026](docs/implementation-foundation-2026-11-21.md) — session handover, established USB results, architecture decision and next device-initialisation milestone.
- [25 November session record](docs/session-record-2026-11-25.md) — successful IOUSBLib interface-6 opening, implementation structure, build/test result, local commit boundary and next protocol-reconciliation task.
- [30 November session record](docs/session-record-2026-11-30.md) — first successful firmware handshake response and next steps.
- [Historical DriverKit scaffold status](docs/driverkit-scaffold-status.md) — retained as a last-resort research option only; not the preferred implementation path.

### Research notes

- [Mavericks driver research](research/mavericks-driver.md) — known-working driver components, symbols and disassembly findings.
- [Driver architecture](research/driver-architecture.md) — an initial map of the original driver's components and unanswered relationships.
- [Apple Silicon research](research/apple-silicon.md) — modern target system, USB descriptor access and interface findings.
- [Modern macOS USB audio observations](research/modern-macos-usb-audio-observations-2026-11-12.md) — read-only interface, Core Audio and system-log findings.
- [18 November hardware detection session](research/hardware-detection-session-2026-11-18.md) — application detection result, unchanged hardware indicators and pending USB-B to USB-C cable test.
- [19 November interface 6 endpoint discovery](research/modern-macos-interface-6-endpoint-discovery-2026-11-19.md) — read-only IOUSBLib endpoint-descriptor query; no interface open or endpoint transfers.
- [Modern macOS IOUSBLib isochronous API compatibility](research/modern-macos-iousblib-isochronous-api-2026-11-23.md) — SDK declaration review of standard and low-latency asynchronous isochronous APIs; no hardware transfer.
- [Firmware handshake investigation](research/firmware-handshake.md) — identified handshake routines and unanswered questions.
- [Original installer inventory and startup linkage](research/original-installer-package-inventory-and-startup-linkage-2026-12-17.md) — maps the archived 10.3.9 package contents to Mbox2CS, the companion boot kext and the main driver's reconstructed startup path.
- [Sample-rate, clock and USB stream control](research/sample-rate-clock-control.md) — 44.1/48 kHz selection, USB endpoint requests, external-rate tracking, alternate settings and AC-3 topology.
- [Historical DriverKit architecture research](research/driverkit-architecture.md) — retained as a last-resort contingency only, after the preferred user-space and firmware routes have been exhausted.
- [Line 6 user-space CoreAudio architecture comparison](research/line6-user-space-coreaudio-architecture-comparison-2026-12-20.md) — a working Apple Silicon daemon/shared-memory/HAL precedent; its libusb Darwin backend uses USBDeviceOpenSeize, so only the HAL/shared-memory architecture is reusable under this project's no-seize rule.
- [Line 6 source review — full-duplex and USB transport findings](research/line6-source-review-full-duplex-and-usb-transport-2026-12-20.md) — detailed inspection of the daemon, shared-memory ABI, HAL callbacks, clocking, packaging and GPL boundary; identifies the full-duplex changes Mbox needs.
- [Integrated user-space architecture — Line 6, Eleven Rack and MboxDIY](research/integrated-userspace-architecture-line6-elevenrack-mboxdiy-2026-12-20.md) — consolidated design for a non-seizing IOUSBHost daemon, Mbox-specific full-duplex transport, feedback-aware clocking, time-addressed shared memory and a four-in/two-out HAL plug-in. MboxDIY's usbaudiod-killing helper is explicitly excluded.
- [USB ownership investigation passes 1–5](research/ownership-investigation-pass-5-independent-user-space-implementations-2026-12-20.md) — Apple no-match configuration, IORegistry child enumeration, independent implementation comparisons, and the remaining no-seize handoff test.
- [IOUSBHost asynchronous isochronous reference](research/ownership-investigation-pass-7-sing-usbip-iousbhost-isochronous-reference-2026-12-20.md) — direct-child interface opening and per-packet isochronous transfer patterns from an independent macOS implementation; capture/seize paths remain excluded.

### Hardware notes

- [Reference systems](hardware/reference-systems.md) — known-working legacy system and modern target.
- [USB identification](hardware/usb-identification.md) — device identifiers and the meaning and limits of USB detection.

## Contributing

Contributions and collaboration are welcome. Useful contributions include macOS audio-driver experience, knowledge of original Mbox 2 hardware or firmware, Windows or Linux driver research, USB protocol analysis, hardware documentation, testing and careful technical review.

Please distinguish direct observations from interpretations and hypotheses. Do not publish copyrighted driver binaries, firmware or documentation without permission. See [Contributing](CONTRIBUTING.md) and the [Security policy](SECURITY.md).

## Project principles

- Preserve original hardware wherever possible.
- Prefer documented, reproducible research.
- Distinguish confirmed findings from assumptions.
- Keep SIP and normal Startup Security enabled.
- Never force USB ownership or disrupt existing system clients.
- Avoid unnecessary changes to working legacy systems.
- Treat successful compilation or USB detection as distinct from working audio.
- Build toward a maintainable, open-source solution.

## Licensing

Project-created software and driver code is licensed under the **GNU General Public License v3.0 (GPL-3.0-only)**. Original project documentation is licensed under the **Creative Commons Attribution 4.0 International (CC BY 4.0)** licence.

These licences apply only to material created for this project. Third-party software, firmware, documentation, research and other materials remain subject to their original licences and permissions.

## A note on the project

This is an independent community research project. It is not affiliated with, endorsed by, or supported by Avid or Digidesign.

Digidesign, Avid and mBox are trademarks of their respective owners.
