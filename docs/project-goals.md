# Project goals

## Main goal

Develop an open-source way to use the original, full-size Digidesign Mbox 2 USB audio interface on modern macOS, with Apple Silicon as the primary target.

The initial development target is an Apple Silicon MacBook Pro with an M1 Pro processor. The intended modern macOS target is currently referred to in this project as **Golden Gate**. Universal Audio LUNA is the initial digital audio workstation (DAW) target for eventual practical use.

These are project goals, not claims that support has already been achieved.

## Functional goals

The research and development work will investigate whether the modern solution can provide:

- Audio input and output through Core Audio.
- **Genuine 24-bit capture is mandatory** for the full-size Mbox 2; a 16-bit-only implementation does not meet the project goal. Playback formats and any other supported modes must be established from evidence.
- 44.1 kHz and 48 kHz sample rates, with 44.1 kHz prioritised for music work.
- Internal clock operation.
- External S/PDIF clock synchronisation, if the hardware and protocol support it.
- Clear status reporting that distinguishes USB/device communication from actual S/PDIF clock lock.

The achievable formats and clocking options must be established from hardware and software evidence. They should not be assumed from the capabilities of other Mbox models.

## Configuration utility

A small native macOS utility is a longer-term goal. It should make essential device status and settings accessible without recreating a full mixer or digital audio workstation.

The initial utility concept is Mbox 2-specific. Its design should remain modular enough that research from other legacy interfaces could inform future work, without promising support for devices that have not been investigated.

## Initial hardware scope

The first target is the original full-size USB Digidesign Mbox 2 (USB VID `0x0dba`, PID `0x3000`).

The Mbox 2 Mini, Mbox 2 Pro, Mbox 2 Micro and other Mbox-family products are not assumed to share the same hardware, firmware or driver behaviour. They are outside the initial implementation scope unless evidence and community contributions justify expanding it.

## Preferred implementation method

The preferred route is a **non-seizing user-space USB service**, a shared-memory audio transport, and a CoreAudio AudioServerPlugIn, with a small native macOS configuration utility.

The preferred route must work within normal macOS security and must not rely on USB seize/capture, terminating Apple's USB audio service, privileged takeover helpers, SIP reduction, kernel extensions, or a paid Apple Developer membership. Its main unresolved gate is obtaining a viable device-readiness and streaming path while respecting existing USB interface ownership.

Two distinct ownership experiments are retained for the app's Diagnostics area:
- A one-shot interface-6 endpoint-zero readiness request, which is the lower-disruption path.
- A no-match configuration handoff, which is state-changing, not simultaneous sharing, and must require explicit confirmation before hardware testing.

Stock firmware analysis and custom-firmware feasibility are parallel fallback research tracks. No firmware flashing or EEPROM access is authorised.

**DriverKit is retained as a last resort, not discarded.** Do not continue its implementation now. Reconsider it only if the preferred user-space route and firmware options have both been properly ruled out. Any reconsideration must first establish a realistic signing, entitlement, installation and distribution path. The project must not assume the user will purchase a paid Apple Developer membership; no such purchase is planned for the current approach.

## Non-negotiable security requirements

The primary development Mac must retain **System Integrity Protection (SIP) enabled and normal Startup Security**.

The project must not require or recommend:
- Disabling or reducing SIP.
- Reduced Security or Recovery-mode security changes.
- Kernel extensions or root-only USB access.
- Forced USB device capture, device-seize fallbacks, or terminating Apple's existing USB audio clients to take ownership.

Any USB access test must use ordinary, non-forcing access. If macOS denies access because an interface is already owned, the test stops. It must not escalate to capture or security reduction.

Software signing, notarisation, permissions and installation risks must be assessed before asking users to install or run a build. A successful build does not imply that the result is safe or ready to install.

## Development principles

- Keep known-working legacy systems available as reference environments.
- Prefer reproducible observations and documented evidence.
- Separate confirmed facts, interpretations, hypotheses and unanswered questions.
- Avoid treating successful USB detection as proof that audio streaming works.
- Design for maintainability and future macOS changes where practical.
- Keep project-created driver and software code open source under GPL-3.0-only.
- License original project documentation under CC BY 4.0.
- Respect the original licences and permissions of all third-party material.
- Keep the original full-size Mbox 2 as the sole initial hardware target.

## Historical status baseline — 23 November 2026

The user-space architecture remains the sole active path. Ordinary USB discovery, interface-6 access and standard read-only descriptor transfers have already been demonstrated on the modern Mac; the transport-independent protocol core and its hardware-independent tests are in place.

Static analysis of the Mavericks driver now maps the four audio-stream interface numbers (2–5), the asynchronous/adaptive transfer-class factory, controller-frame-based stream start scheduling, and the low-latency isochronous frame-list paths. The read and write paths use separate frame-list routines; the write path passes FeedbackData. The exact legacy USB submission virtual methods and several table fields remain unresolved. See [the 23 November transport analysis](../research/legacy-audio-transport-2026-11-23.md).

The immediate milestone remains a fully reconciled and explicitly approved device-initialisation test leading to the expected Mbox 2 LED state. Core Audio playback/capture and LUNA validation remain later milestones. No firmware initialisation, LED test, USB endpoint transfer, audio streaming, Core Audio input/output or LUNA operation has been demonstrated on the modern Mac.
