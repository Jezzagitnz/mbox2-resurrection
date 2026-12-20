# Development roadmap

This roadmap records the current evidence and the intended sequence of work. A planned milestone is not complete until its result has been demonstrated and documented.

## Evidence labels

Use these labels consistently:

- **Confirmed** — directly supported by repeatable observation, source code, or reliable documentation.
- **Strong indication** — supported by evidence, but an important part remains unverified.
- **Hypothesis** — a plausible explanation that needs testing.
- **Open question** — not yet answered by available evidence.
- **Not tested** — no test has yet been performed.

## Current project direction — 21 December 2026

This is the live project status. The dated sections below are historical research records and must not override this current direction.

### Preferred implementation

Build a modern **non-seizing user-space USB service → shared-memory audio transport → CoreAudio AudioServerPlugIn**. The architecture is preferred, but the complete service, transport runtime and HAL are not yet implemented or demonstrated.

The hard gate is Mbox-specific device readiness and streaming-interface ownership. Do not repeat basic USB enumeration or interface-inventory work without a new, testable hypothesis.

### Ownership routes to test

Both routes must be represented as separate, clearly labelled options in the companion app's Diagnostics area:

1. **Interface-6 endpoint-zero readiness request:** the lower-disruption, one-shot Mavericks request through the already-open interface-6 handle. Manual only; no polling or automatic follow-up. A response byte of `0x01` means retry/loading, not ready.
2. **No-match configuration handoff:** ordinary parent-device access followed by configuration selection with interface matching disabled, direct child-interface enumeration, and ordinary child opens. This changes device configuration/interface publication, is not a sharing mechanism, and remains unproven. Hardware execution requires a separate explicit user confirmation.

Neither route may use seize/capture, terminate Apple's USB services, privileged helpers, root-only takeover, SIP reduction, kernel extensions or automatic fallback escalation.

### Firmware fallback

In parallel, inspect the official stock 1.43 firmware image statically and assess the custom-firmware possibility. Verify provenance, hashes, controller/EEPROM assumptions and recovery feasibility before treating custom firmware as practical. No firmware flashing, EEPROM access or physical modification is authorised by this roadmap.

### DriverKit — last resort only

DriverKit research and existing scaffolding are retained; they are **not deleted and not the current implementation plan**. Revisit DriverKit only after both the preferred user-space/ownership research and the stock/custom firmware options have been properly exhausted. Any reconsideration must first establish a realistic signing, entitlement, installation and distribution route. The project must not assume the user will pay for an Apple Developer membership; no paid membership is planned or required for the current preferred route.

### Implementation priorities after the ownership gate

- Wire existing protocol models into a real asynchronous isochronous USB service.
- Establish a tested shared-memory boundary and sample-format conversion.
- Implement the AudioServerPlugIn with lock-safe, bounded callbacks.
- Prove actual full-duplex operation: four inputs, two outputs, genuine packed 24-bit capture, and supported sample rates.
- Only then validate in LUNA and complete the everyday companion-app experience.

### Companion app

The normal application should show truthful device/driver/audio status and supported preferences. Engineering-only controls belong in a separate Diagnostics area. Both ownership routes must be present there, with the no-match route explicitly marked as state-changing and confirmation-gated. Preview-only controls must not be presented as operational settings, and no ready state may be shown without verified stream health.

### Repository cleanup policy

Preserve unique research and historical evidence. The old `.before-*` source snapshots have been moved verbatim to [the source-snapshot archive](archive/source-snapshots/README.md) after checking for filename references. The older rolling progress RTF is retained in [the historical archive](archive/README.md). Treat dated session records as historical evidence, not competing current status; maintain one clearly identified current roadmap. Compare historical branches before archiving or deleting them. Preserve the exact 646-byte USB descriptor fixture and its SHA-256 in the active implementation branch.

### Current evidence boundary

USB enumeration, descriptor capture and ordinary interface-6 access are established. They do not prove device initialisation, audio-stream ownership, a working USB transport, CoreAudio streams, or LUNA operation. Builds and source-level API feasibility reviews must be labelled separately from hardware results.

### Historical record — 22 November clarification (superseded by the current project direction above)

The latest static review confirms the Mavericks driver's `FirmwareHandshake(false)` request is a one-byte vendor control read (`0xC0 / 0x85`, `wValue=1`, `wIndex=1`, `wLength=1`). A successful response containing `0x01` causes a 300 ms delay and retry, with up to 30 retries after the initial attempt. In the inspected `initHardware()` path, interface-rematching calls for interfaces 0 and 6 precede this handshake on the relevant branch; the concrete `RayDevice::CreateAudioEngines()` override follows successful setup.

The Linux boot quirk uses the same `bmRequestType=0xC0` / `bRequest=0x85` pair, but a distinct 18-byte request (`wIndex=0`, `wLength=18`) and a different response interpretation and polling schedule. A parameter-order audit corrected an earlier mistaken claim that the request type and request number were reversed; see the 16 December boot-reconstruction addendum. These exchanges must remain separate until their relationship is established. A separate five-stage `DigiHandshake::Do` mechanism is present, but its stage operations and relationship to startup remain unresolved. The short 22 November review did not inspect those helper bodies because the user could not run the final command; do not record that analysis as complete.

### Completed and evidenced foundations

- **Confirmed:** The original full-size Mbox 2 is identified as USB VID `0x0dba`, PID `0x3000`.
- **Confirmed:** The device already appears in macOS Audio MIDI Setup. This is device enumeration, not proof of working audio.
- **Confirmed:** Ordinary user-space USB discovery has identified the device and read its descriptors.
- **Confirmed:** An `IOUSBHostInterface` object for interface 6 was initialised using ordinary `IOUSBHostObjectInitOptionsNone` access, then released cleanly.
- **Confirmed:** Through that interface object, a standard read-only USB GET_DESCRIPTOR device request returned all 18 bytes and identified the Mbox 2.
- **Confirmed:** The full 646-byte configuration descriptor has been read and parsed; seven interfaces and their alternate settings/endpoints are documented.
- **Confirmed locally:** The existing Host application was detached from its DriverKit dependency and its standalone macOS target built successfully with Xcode 27.2. The corresponding project-file change is not yet published on the main branch.
- **Confirmed:** The legacy Mavericks driver and Linux Mbox 2 boot quirk have been examined. Their startup request sequences are not yet reconciled.

### Not demonstrated

- The device-specific firmware/device initialisation sequence on modern macOS.
- The expected all-LEDs-on state.
- USB audio endpoint transfers or streaming.
- Working Core Audio input and output.
- Operation in Universal Audio LUNA.

Audio MIDI Setup visibility, descriptor reads and a successful application build are not evidence of working audio.



### Historical record — 23 November 2026: legacy audio transport mapped; Eleven Rack references rechecked

- **Confirmed by static disassembly:** The legacy kStreamInterfaceE table contains four 12-byte records and the engine matches USB interface numbers 2, 3, 4 and 5 when creating audio interface services. These are the four Mbox 2 AudioStreaming interfaces already present in the parsed configuration descriptor.
- **Confirmed by static disassembly:** CreateAudioInterface() maps selector 3 to AdaptiveRead, 4 to AdaptiveWrite, 5 to AsyncRead and 6 to AsyncWrite. The call sites that supply each selector have not yet been fully traced; do not assign a class to a specific endpoint from this mapping alone.
- **Confirmed by static disassembly:** GetAlternateSettingInfo() searches 12 records in kAltInfoE with 28-byte stride, keyed by interface number and alternate-setting number, and copies a 28-byte structure. Remaining field meanings are open.
- **Confirmed / strongly corroborated:** The legacy engine schedules stream start using the USB controller frame counter. Its target is current frame +2, with four-frame alignment for the asynchronous path; a worker waits for the target frame.
- **Confirmed by static disassembly and symbols:** Audio uses IOUSBLowLatencyIsocFrame frame lists and separate asynchronous read/write submission and completion handlers. The inspected read submit path builds two frame records; the write path builds four and passes FeedbackData. The exact USB submission virtual methods remain unresolved.
- **Confirmed:** The engine routes playback and capture through active interface services; the service TransferAudio() is a state-checking dispatcher, not the underlying USB transfer itself.
- **Engineering implication:** the Mbox 2 transport needs separate isochronous input/output paths, queued frame lists/buffers, asynchronous completion handling, controller-frame scheduling where supported, and explicit feedback/packet-capacity handling. The old kernel API is not assumed to be directly available in modern user space.
- **Apple Silicon Eleven Rack check:** source uses IOUSBLib asynchronous isochronous reads/writes and a version-7 shared ring. Capture uses an SPSC FIFO; playback is time-addressed using Core Audio output sample time. This is a key AudioServerPlugIn lesson: a simple append-only playback FIFO may fail under multi-client WriteMix scheduling. Its engine's USBDeviceOpenSeize() fallback remains prohibited for Mbox 2 and must not be copied.
- **Apple Silicon Eleven Rack discussion check:** issues #1 and #2 still have no comments or maintainer replies; no public PR was found. The playback-dropout analysis document's status line appears stale relative to the current source's time-addressed playback ring; treat this as a documentation inconsistency pending upstream confirmation.
- **Linux Eleven Rack check:** PR #1 (implicit-feedback packet capacity) and PR #2 (Tauri editor) are merged, with no PR comments or review submissions. The Linux project documents device-specific descriptor bounds, playback packet normalization, a 2 ms playback lead and delayed USB completion/giveback investigations. Its current latest visible activity is editor/manual work and a 0.1.2 release candidate, not a new audio transport result.
- **Important separation:** Eleven Rack's USB ID is 0dba:b011, not Mbox 2's 0dba:3000. Do not copy its endpoint numbers, channel arithmetic, feedback assumptions, packet ceilings or playback lead. Transfer only general engineering lessons and validate against Mbox 2 evidence.
- **Not attempted:** no vendor-specific/state-changing USB request, SET_CONFIGURATION, SET_INTERFACE, pipe submission, endpoint transfer, audio stream, firmware initialisation or LED test.
- Full evidence and links: [23 November session record](session-record-2026-11-23.md) and [legacy audio transport analysis](../research/legacy-audio-transport-2026-11-23.md).

## Non-negotiable security boundary

The primary Mac must keep **SIP enabled and normal Startup Security unchanged**.

The project will not use kernel extensions, Reduced Security, Recovery-mode changes, root-only USB access, forced USB capture, device-seize fallbacks, or termination of Apple's existing USB audio clients to obtain device ownership.

USB experiments must use ordinary, non-forcing access. If the required interface is already owned and normal access is denied, stop and record the result. Do not escalate.

## Next development stages

### Stage 1 — Resolve the ownership/readiness gate

- Complete source-level verification of the existing interface-6 one-shot request and ensure its UI is explicit, manual and non-polling.
- Add the no-match configuration handoff as a separate Diagnostics workflow. Keep its configuration-changing step behind a clear warning and explicit confirmation.
- Compare both routes against read-only before/after ownership and CoreAudio observations. Do not infer readiness from a control-request response alone.
- Do not run either state-affecting hardware test without a fresh warning and explicit user approval.
- Keep Apple's native USB Audio path as a separate possibility: determine whether the Mbox-specific startup sequence can make the built-in class driver publish usable streams while Apple retains interfaces.

### Stage 2 — Stock firmware and custom-firmware feasibility (parallel fallback research)

- Obtain and statically inspect the official 1.43 updater and firmware payload; record provenance, hashes and structure.
- Determine whether the reported controller and EEPROM parts match the exact board revision.
- Compare firmware boot/readiness, descriptors, codec, DMA and four-channel capture requirements.
- Do not flash firmware, access EEPROM or modify hardware.

### Stage 3 — Complete the user-space audio vertical slice

Only after an ownership route is demonstrated:

- Connect the existing protocol core to real asynchronous isochronous USB submissions and completions.
- Establish the USB service/shared-memory/HAL process boundary and tested format conversion.
- Implement one capture path and one playback path end to end, then add the second capture pair.
- Prove four inputs, two outputs and genuine 24-bit capture; test stability, feedback, clocking and recovery.

### Stage 4 — CoreAudio and LUNA validation

- Verify real playback and capture through macOS CoreAudio, independently of a DAW.
- Verify supported sample rates and clock behaviour from actual device state.
- Validate recording and playback in Universal Audio LUNA only after CoreAudio operation is stable.

### Stage 5 — Everyday companion application and release

- Separate Overview, Audio, Preferences and Diagnostics.
- Keep both ownership tests in Diagnostics, with clear risk labels and explicit confirmation for configuration changes.
- Keep preview-only controls visibly non-operative until implemented.
- Remove engineering-only controls from release builds after beta; retain only non-invasive support diagnostics.
- Document signing, permissions, installation and recovery requirements without assuming a paid Apple Developer membership.

## Later investigations

Other Mbox-family devices and unrelated audio interfaces are outside the initial target. They should not distract from the original full-size Mbox 2.

## Completion criteria

A stage is complete only when its claims are backed by recorded evidence. Builds, packages, unit tests and device detection are useful milestones, but none independently proves successful firmware initialisation or working audio input and output.

### 19 November 2026 — ordinary USB interface access and control-transfer milestone

- **Confirmed on hardware:** The M1 Pro MacBook Pro enumerated the original Mbox 2 IOUSBHostInterface services and found interface 6 using registry properties for VID 0x0dba, PID 0x3000, and interface number 6.
- **Confirmed on hardware:** An IOUSBHostInterface object for interface 6 was created with ordinary IOUSBHostObjectInitOptionsNone access, then destroyed and released successfully.
- **Confirmed on hardware:** Through that interface object, one standard, read-only USB GET_DESCRIPTOR device-descriptor request completed successfully. All 18 requested bytes were transferred and the returned descriptor identified VID 0x0dba, PID 0x3000, device revision 0x0138.
- **Important boundary:** This proves ordinary interface access and one successful USB control transfer. It does **not** prove firmware initialisation, device/engine activation, LED control, audio streaming, Core Audio publication, or audio input/output.
- **Not attempted:** No seize/capture operation, configuration change, alternate-setting change, pipe creation, endpoint transfer, firmware handshake, sample-rate request, or audio streaming operation was performed.
- **LED expectation:** A standard device-descriptor read does not request hardware initialisation or an LED-state change. No LED response is expected from this test. The physical LED state after the descriptor request was not recorded as part of the transfer output.

See [the 19 November USB control-transfer session record](../research/usb-control-transfer-session-2026-11-19.md) for the request fields, exact returned bytes, parsing, cleanup, and limitations.


### 19 November 2026 — configuration descriptor cross-check

- **Confirmed on hardware:** A second standard, read-only GET_DESCRIPTOR request returned the 9-byte configuration header: `09 02 86 02 07 01 00 80 FA`.
- **Confirmed on hardware:** The header reports a total configuration length of **646 bytes**, seven interfaces, configuration value 1, bus-powered attributes, and 500 mA maximum power.
- **Strong cross-check:** The 646-byte total exactly matches the configuration-length prerequisite used by the Linux Mbox 2 boot quirk. This supports the conclusion that the Linux quirk recognises this hardware configuration.
- **Important limitation:** The matching length does not prove that the Linux boot-status request or its subsequent initialisation steps are interchangeable with the Mavericks driver sequence, nor does it authorise sending either request.
- **Not attempted:** No full configuration read, configuration selection/change, alternate-setting change, firmware/vendor request, endpoint transfer, sample-rate request, or audio operation.
- **Next:** Continue static comparison of the two startup paths before proposing any further hardware request.

The exact request, returned bytes, parsing, and safety boundaries are recorded in [the 19 November USB control-transfer session record](../research/usb-control-transfer-session-2026-11-19.md).


### 19 November 2026 — complete configuration descriptor parsed

- **Confirmed on hardware:** A standard read-only GET_DESCRIPTOR request returned the full 646-byte configuration descriptor through ordinary IOUSBHost access to interface 6.
- **Confirmed:** Offline parsing identified seven interfaces, their alternate settings, and all endpoint addresses, directions, transfer types and maximum packet sizes. The detailed map is in [the USB control-transfer session record](../research/usb-control-transfer-session-2026-11-19.md).
- **Confirmed from descriptors:** The PCM AudioStreaming paths advertise Type I, two-channel, 24-bit samples in three-byte subframes, with a continuous 8–48 kHz range.
- **Strong cross-check:** Interface 6 endpoints `0x02` OUT and `0x81` IN match the MIDI endpoints used by the Linux quirk. Endpoint `0x82` IN remains unexplained.
- **Important caution:** Interface 0 has a DFU-related class/subclass identifier, but the seven-byte class-specific descriptor is not enough to claim a standard operational DFU interface.
- **Not attempted:** No endpoint pipe or endpoint transfer, alternate-setting change, firmware request, USB reset, sample-rate operation or audio streaming was performed.


### 21 November 2026 — standalone Host build and next-session boundary

- **Confirmed locally:** The existing `Mbox2DriverHost` macOS application target was detached from its DriverKit target dependency and System Extensions embedding phase.
- **Confirmed locally:** `plutil -lint` passed for the edited Xcode project file, the DriverKit target remained separate, and the Host target built successfully with Xcode 27.2 using `xcodebuild -target Mbox2DriverHost`.
- **Important boundary:** This was a standalone application build. It did not integrate or re-run the already demonstrated USB discovery/interface-6 code, and it did not initialise the Mbox 2.
- **Next:** Resume at Stage 1 above: reconcile and document the device initialisation sequence required for the all-LEDs-on milestone. Do not restart USB enumeration, Audio MIDI Setup visibility, descriptor reading or interface-6 attachment.

See [Implementation foundation — 21 November 2026](implementation-foundation-2026-11-21.md) for the concise session handover.


### Historical record — 22 November 2026: user-space architecture reaffirmed and startup evidence updated

- **Decision reaffirmed:** The Eleven Rack-style user-space approach is the sole active architecture: ordinary user-space USB communication, a transport-independent Mbox 2 protocol core, a Core Audio integration component, and shared-memory audio transport where appropriate.
- **Parked:** DriverKit is not to be developed, investigated further, or treated as a fallback unless the project owner explicitly reopens the decision.
- **Primary external architecture reference:** [Matt Housley's Eleven Rack Driver](https://github.com/Matt-Housley/eleven-rack-driver) is the relevant Apple Silicon macOS implementation (arm64, macOS 13+), not the Linux ALSA project. Its README and source describe a user-space USB engine (`erengine`), a Core Audio `AudioServerPlugIn` loaded by `coreaudiod`, a shared-memory audio ring, and a menu-bar supervisor. The engine uses IOUSBLib device/interface objects, opens streaming interfaces, selects alternate settings, discovers isochronous pipes, and schedules asynchronous isochronous transfers. This is the primary architecture and implementation reference for our macOS work.
- **Important difference / constraint:** The Eleven Rack engine attempts `USBDeviceOpen()` and falls back to `USBDeviceOpenSeize()` on exclusive-access failure. Our Mbox 2 project has an explicit no-forced-takeover/no-seize constraint, so that fallback must not be copied. Our already-proven interface-6 attachment uses the ordinary `IOUSBHostInterface` user-space API; we must choose and validate the correct Mbox 2-compatible interface/transfer path without taking ownership of unrelated interfaces or seizing the device.
- **Eleven Rack repository discussion checked:** There are two open issues and no pull requests in the reviewed repository. Issue #2 is the USBDeviceOpenSeize/SIP/signing question we raised; it has no maintainer reply. Issue #1 reports a device disconnect/endpoint 0x83 transaction-error recovery problem; it also has no comments. Do not treat either issue as resolved by maintainer guidance.
- The Linux [Elevenrack-driver-linux](https://github.com/kdbo/Elevenrack-driver-linux) project remains a secondary protocol/USB-audio reference only; its ALSA implementation is not our target architecture.
- **Confirmed from existing Mavericks disassembly notes:** `FirmwareHandshake(false)` uses request `0xC0/0x85`, `wValue=1`, `wIndex=1`, `wLength=1`; response byte `0x01` triggers a 300 ms retry delay, up to 30 retries after the initial request.
- **Confirmed from existing disassembly notes:** The relevant `initHardware()` branch attempts interface rematching for interface numbers 0 and 6, performs the one-byte handshake, and then calls the concrete `RayDevice::CreateAudioEngines()` override on the successful path. Static analysis does not establish the runtime outcome of those rematches.
- **Confirmed distinction:** The Linux boot quirk's 18-byte `0xC0/0x85` exchange (`wIndex=0`) is not interchangeable with the Mavericks one-byte request.
- **Open:** The separate five-stage `DigiHandshake::Do` routine remains unmapped. The planned short grep review was not completed in this session.
- **Not attempted:** No vendor-specific or state-changing USB request, endpoint transfer, configuration/alternate-setting change, firmware initialisation or LED test was performed.
- **Immediate milestone:** First justified and explicitly approved bidirectional USB communication sufficient to initialise the Mbox 2 and illuminate its expected LEDs.
- **Following milestone:** Working Core Audio playback and capture, followed by LUNA validation.


## 30 November 2026 — first successful firmware handshake response

- Confirmed on hardware: request 0xC0/0x85, value 1, index 1, length 1 returned status 0 and response byte 0x01.
- This is a successful handshake response, not completed device initialisation.
- One manually triggered request was sent. No polling, reset, seize or alternate-setting change occurred.
- Review the original driver's 300 ms polling interval, retry limit and exit conditions before implementing a bounded polling diagnostic.
- Keep the distinct Linux 18-byte boot-status request separate.
- The application bundle is named mBox 2 Control.app, not Mbox2Control.app.
- See docs/session-record-2026-11-30.md.


### 16 December 2026 — USB ownership and boot-status request correction

The no-dext architecture gate is now explicit: a custom AudioServerPlugIn cannot assume it can take over USB audio interfaces still owned by Apple’s USB Audio service. Apple TN3190 requires a codeless dext to inhibit the built-in class driver when the plug-in replaces it. The no-dext path must therefore either use streams successfully exposed by Apple’s built-in driver or remain unable to stream; interface 6 control alone cannot transport audio from interfaces 2, 4 and 5.

A focused read-only ownership probe has been added and compile-verified in GitHub Actions. It reports current `UsbExclusiveOwner` values for interfaces 2/4/5/6 and performs one ordinary device-level open/close. It does not open interfaces or issue requests. This remains unrun on the target Mac because that machine is unavailable.

A separate source audit corrected the Linux boot-poll parameter order: Linux calls `snd_usb_ctl_msg(request=0x85, requesttype=0xC0, value=1, index=0, length=18)`. This shares the same request pair as the Mavericks one-byte handshake (`0xC0/0x85`) but differs in index and length. The next static investigation is the meaning of index 0 versus 1 and whether the Linux pre-audio boot poll can explain why macOS sees attached AudioStreaming interfaces but no usable Core Audio formats. No further USB requests are authorised or planned in this pass.
