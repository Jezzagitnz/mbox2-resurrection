# mBox 2 Resurrection

**An open-source effort to bring the original Digidesign mBox 2 USB audio interface back to life on modern macOS.**

**Project status: User-space implementation selected; USB discovery and interface-6 access demonstrated; device initialisation is the next milestone.**

## About the project

The original Digidesign mBox 2 was a USB audio interface designed for an earlier generation of Mac and Windows systems. Its original drivers are no longer suitable for modern macOS, leaving otherwise functional hardware difficult to use.

This project investigates the hardware and its communication protocols, studies the original driver architecture, and develops a modern macOS solution for Apple Silicon.

## Hardware scope

The initial target is the **original full-size USB Digidesign Mbox 2** (USB VID `0x0dba`, PID `0x3000`).

The Mbox 2 Mini, Mbox 2 Pro, Mbox 2 Micro and other family products are not assumed to share the same hardware or protocol. They are outside the initial implementation scope.

## Current status — 21 December 2026

The project is developing a **non-seizing, user-space USB service with a shared-memory audio transport and a CoreAudio AudioServerPlugIn**. This is the preferred implementation direction, not yet a working driver. The central unresolved gate is how to initialise the Mbox 2 and obtain a viable streaming path while respecting Apple's existing USB ownership.

### What is established

- The target is the original full-size Mbox 2 (VID `0x0dba`, PID `0x3000`), not the Mini, Pro or Micro.
- macOS enumerates the device and exposes it in Audio MIDI Setup, but valid audio streams and channels have not been established.
- The 646-byte USB configuration descriptor has been captured and analysed.
- Ordinary, non-seizing access to interface 6 and a standard device-descriptor request have been demonstrated.
- The original Mavericks startup sequence, handshake, audio-engine structure and transport have been reverse-engineered in substantial detail.
- The protocol foundation includes packed 24-bit capture, feedback/packet scheduling models, capture-pair alignment and time-addressed playback concepts.
- The companion app contains manual diagnostics, including an interface-6 handshake probe. The separate no-match configuration handoff path remains to be completed and must be confirmation-gated.
- Community Line 6 source provides useful daemon/shared-memory/HAL architecture lessons, but its seize-based USB opening is explicitly excluded.

### What is not yet working

- No completed long-running USB audio service is connected to the Mbox's isochronous endpoints.
- No operational shared-memory audio runtime or AudioServerPlugIn has been demonstrated.
- No verified four-input/two-output CoreAudio streams, genuine 24-bit capture, playback, or LUNA operation.
- Neither ownership route has been proven on the target hardware:
  1. the lower-disruption interface-6 endpoint-zero readiness request while Apple retains streaming interfaces;
  2. the ordinary no-match configuration handoff, which changes configuration/interface publication and requires separate explicit approval before hardware testing.
- Stock firmware 1.43 and custom-firmware feasibility remain static-analysis work only.

### Priorities

1. Resolve the ownership/readiness gate using ordinary, non-forcing access. Both ownership experiments belong in the app's separate Diagnostics area: interface-6 one-shot request and no-match configuration handoff. The latter must clearly warn that it is state-changing and require explicit confirmation.
2. In parallel, statically inspect stock firmware 1.43 and assess custom firmware as a fallback. No firmware flashing or EEPROM access is authorised.
3. Once an ownership route is proven, wire the existing protocol models into a complete USB-service → shared-memory → CoreAudio vertical slice, then expand to four inputs and two outputs.
4. Make the companion app a normal device utility, with engineering tests separated into Diagnostics.
5. Preserve DriverKit research as a **last resort only**. Do not develop it or make it the current plan. Reconsider it only after the user-space route and firmware options have been properly ruled out, and only after its signing, entitlement and distribution requirements can be met without assuming the user will purchase a paid Apple Developer membership.

**Not demonstrated:** device initialisation, operational USB audio streaming, valid CoreAudio input/output, or LUNA operation.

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
