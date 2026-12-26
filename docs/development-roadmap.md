# Development roadmap

This roadmap records the current evidence and the intended sequence of work. A planned milestone is not complete until its result has been demonstrated and documented.

## Evidence labels

Use these labels consistently:

- **Confirmed** — directly supported by repeatable observation, source code, or reliable documentation.
- **Strong indication** — supported by evidence, but an important part remains unverified.
- **Hypothesis** — a plausible explanation that needs testing.
- **Open question** — not yet answered by available evidence.
- **Not tested** — no test has yet been performed.

## Current authoritative state — 26 December 2026

**Active integration branch:** `integration/pcm24-reconciled-2026-12-26` (draft PR #58, based on the latest consolidated PR #56 head).

**Consolidation rule:** this is the sole integration line for current app, USB-engine, and shared-memory/HAL work. Do not add new implementation commits to the source branches for PRs #45, #46 or #47. Preserve those branches and PRs as historical source material until the consolidated PR has been reviewed and accepted.

**Integrated foundations**
- PR #45 companion-app rebuild and PR #46 corrected topology / asynchronous IOUSBHost transport are the application and USB-engine baseline.
- PR #47 shared-memory ABI, transport clock, packed-S24/float32 conversion, USB packet-ring adapter, HAL bridge and cross-process tests are integrated as a second parent.
- PR #58 carries the offline PCM validation from PR #57: exhaustive 24-bit conversion coverage, multichannel sequence checks, fractional cadence, synthetic signal fidelity, buffering simulation and per-channel level-meter tests. PR #57 remains open as source history.
- The launchd/XPC memory-entry prototype now maps the actual ABI-v2 transport region and exercises both directions: the service reads a client-published playback frame and writes a four-channel capture frame through the shared rings.
- The app's front-facing Overview / Audio / Preferences / Diagnostics design is retained. The Core Audio stream-publication inventory is included in Diagnostics; the older duplicate Debug-only UI was not copied over.
- The redundant parent-device firmware-polling diagnostic was removed during integration. The one-shot interface-6 readiness test remains a separate, unperformed hardware experiment.
- The separate `docs/implementation-roadmap-2026-12-25.md` and repeated ownership passes 8/9 were not copied into the integration branch. Their non-duplicative findings are represented in the existing research notes and this roadmap.

**Architecture boundary**
- First priority remains restoring usable stream publication for the physical Mbox device already visible in Audio MIDI Setup.
- Normal, non-displacing USB access remains the constraint. No seize, forced Apple-service termination, SIP change, privileged helper, kernel extension, DriverKit/dext or firmware write is introduced.
- Shared-memory and HAL foundations are engineering groundwork, not a completed live driver. The HAL/USB transport is not yet connected end-to-end or verified with hardware.
- The codeless-dext requirement for a replacement AudioServerPlugIn remains a no-Dext compatibility gate, not permission to add a dext.

**Next engineering gates**
1. Companion-app Xcode 27 build, signature verification and development DMG packaging are now green. Xcode 27.1 on macOS 27.0.1 built the full app, verified its ad-hoc signature and uploaded the app bundle plus DMG as artifact 17884917224. The DMG is not notarised and is not a driver installer.
2. Review the merged Swift diagnostic and UI source for type-check and concurrency issues.
3. Wire the tested USB completion-to-packed-ring adapter into the actual isochronous transport worker.
4. Integrate the POSIX shared-memory backend into the AudioServerPlugIn lifecycle. APM44 Bridge provides a strong precedent: its HAL plug-in creates/maps a named POSIX shm ring inside CoreAudio and a normal user process opens it, without an ongoing privileged XPC helper. Our same-user ABI-v2 test now exercises the desired reverse direction (engine creates; HAL-side process reopens), but the Mbox plug-in must still prove this under the real CoreAudio host and implement safe discovery, permissions, generation and stale-mapping recovery. Keep Mach XPC as a validated experiment, not the assumed production path.
5. At the next permitted MacBook session, run the read-only physical Core Audio inventory first. Only after reviewing that baseline should the user decide whether to run the one-shot interface-6 request.

**Hardware status:** no Mbox hardware was accessed. No USB requests, interface opens, alternate-setting changes, service termination, resets, or firmware operations were performed.

---

## Historical baseline — 23 November 2026

The project has selected the **Eleven Rack-style user-space architecture** as its sole implementation path. DriverKit and kernel extensions are not fallback options.

### 22 November clarification — startup evidence and next milestone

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



### 23 November 2026 — legacy audio transport mapped; Eleven Rack references rechecked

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

## Selected architecture — Eleven Rack-style user-space implementation

This is the sole active implementation path. Do not develop a DriverKit or kernel-extension fallback.

The implementation is based on ordinary user-space USB communication, a transport-independent Mbox 2 protocol layer, and a Core Audio integration layer. The intended separation is:

- **USB transport/helper:** ordinary app-level USB access for the Mbox 2 protocol and device I/O.
- **Protocol core:** transport-independent request construction, response parsing and device state.
- **Core Audio integration:** publish a usable input/output device and bridge audio safely between the USB engine and Core Audio.
- **Configuration utility:** expose connection, device state and supported settings without taking ownership by force.

The precise helper/plug-in process boundary, Audio Server Plug-in lifecycle, signing and packaging requirements must be validated against the target macOS SDK. Do not claim those details are solved merely because the USB API experiment succeeded.

### Security boundary

- Keep SIP and normal Startup Security unchanged.
- Use ordinary, non-forcing USB access only.
- No DriverKit/kernel-extension fallback.
- No device seize/capture, root-only takeover, or termination of Apple's USB audio services.
- If normal access to a required interface is denied, stop and record the limitation. Do not escalate.

### Transport-independent protocol core

The protocol core must remain independent of the USB transport. The Mavericks driver contains a one-byte firmware handshake using request `0x85`; the Linux Mbox 2 quirk uses a different 18-byte boot-status request. Their relationship and ordering remain unresolved. Do not merge the two sequences by assumption.

## Next development stages

### Stage 1 — First bidirectional USB communication and device initialisation (LED milestone)

This is the immediate next milestone. Discovery, Audio MIDI Setup visibility, descriptor reading and ordinary interface-6 attachment are already demonstrated; do not repeat them.

- Continue only the specific static analysis needed to reconcile the Mavericks and Linux startup paths, including the unresolved five-stage `DigiHandshake::Do` helpers.
- Reconcile the different handshake/status requests, their parameters, order, expected responses and retry behaviour.
- Identify the complete initialisation sequence required to bring the Mbox 2 into its operational state.
- Document each request and the evidence supporting it.
- Do not send a firmware/vendor-specific or state-changing request until the sequence is reconciled, the exact test is justified, and the user explicitly approves it.
- Success criterion: the device initialises and all expected Mbox 2 LEDs illuminate, with no forced interface capture or security reduction.

### Stage 2 — Core Audio input/output (after the LED milestone)

After device initialisation is demonstrated:

- Integrate the proven ordinary USB access into the standalone user-space application architecture.
- Establish the supported Core Audio device-publication path.
- Implement playback and capture, initially testing each direction independently.
- Establish reliable buffering, timing and error handling.
- Confirm genuine two-way audio I/O through macOS, not merely appearance in Audio MIDI Setup.
- Do not claim success until real audio has been played and captured.

### Stage 3 — Universal Audio LUNA validation

After Core Audio input and output both work:

- Select the Mbox 2 as LUNA's audio device.
- Verify playback and recording.
- Then validate supported sample formats, 44.1/48 kHz rates and internal/external clock behaviour as evidence permits.

### Stage 4 — Complete the configuration utility

The native macOS utility should eventually:
- Show whether the Mbox 2 is detected, initialised and communicating.
- Show clock source and lock state only when measured reliably.
- Expose supported sample-rate and format settings.
- Remain focused on essential device configuration.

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


### 22 November 2026 — user-space architecture reaffirmed and startup evidence updated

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


### 25 December 2026 — physical zero-channel diagnosis refined

- **Clarification:** the physical Mbox 2 already appears in Audio MIDI Setup. Device discovery is not the blocker; it is present with no valid formats / zero published audio channels.
- **USB Audio specification cross-check:** alternate setting 0 is the expected zero-bandwidth idle setting for AudioStreaming interfaces. The modern IORegistry observation that interfaces 2–5 currently show alternate setting 0 is therefore not, by itself, evidence of a malformed descriptor or failed stream setup.
- **Confirmed from the complete hardware descriptor:** interfaces 2 and 3 expose isochronous OUT endpoints and small IN endpoints on alternate settings 2 and 3; interfaces 4 and 5 expose isochronous IN endpoints on alternate settings 2 and 3. Interface 3 also has alternate setting 6 for a distinct output path.
- **Confirmed from Mavericks static analysis:** the original engine selects alternate setting 6 when AC-3 is enabled; otherwise it selects setting 2 when the clock-source preference byte is 1, or setting 3 for other values. The byte's meaning remains unresolved. Linux's use of interface 2 alt 2 and interface 4 alt 2 at 24-bit/48 kHz is a separate reference, not proof of the Apple driver's desired mapping.
- **Diagnostic distinction:** the key symptom remains absence of Core Audio stream IDs / channel configuration, not the idle alternate-setting state. An interface's `AppleUSBAudioStreamPropertiesReady` property and attached `usbaudiod` client do not prove that Core Audio published a stream object or valid formats.
- **New research note:** [Physical Mbox 2 zero-channel diagnostic interpretation](../research/physical-mbox-zero-channel-diagnostic-interpretation-2026-12-25.md) records the layers, evidence limits and revised read-only investigation order.
- **Next:** run the app's physical-device Core Audio inventory when the MacBook is available. If no stream IDs exist, focus on AudioControl/AudioStreaming descriptor acceptance and startup state. If IDs exist, inspect direction, stream properties, formats and channel configuration. Do not change alternate settings or compete with Apple's service as a diagnostic shortcut.
- **No hardware access or USB operation occurred in this pass.**


### 25 December 2026 — Apple TN3190 and no-Dext boundary

- Reviewed Apple's current TN3190 USB audio guidance. On macOS Tahoe 26 and later, legacy IOAudioFamily registry services (`AppleUSBAudioEngine`, `AppleUSBAudioDevice`, `AppleUSBAudioStream`) are no longer published; use Core Audio properties directly for physical device and stream diagnosis.
- Apple also states that an `AudioServerPlugIn` without a DriverKit extension needs a codeless dext to inhibit Apple's built-in USB audio class driver. This is incompatible with our current no-DriverKit/no-Dext constraint for a replacement-driver architecture.
- This strengthens the priority of recovering the already-enumerated physical Mbox Core Audio device. Keep the independent HAL/USB transport as a constrained fallback/prototype, not a production path assumed to coexist with Apple's USB audio service.
- Research note: [Apple USB audio guidance and no-Dext architecture boundary](../research/apple-usb-audio-guidance-no-dext-boundary-2026-12-25.md).
- The Swift Core Audio diagnostic was corrected for the `AudioObjectID` system-object type mismatch (commit `4cad549`). The macOS CI rerun is queued; no passing result yet.
- No hardware access or USB operation occurred.


- Extended the app's temporary Debug Core Audio inventory to include physical-device UID, model UID, transport type, nominal sample rate, alive state and running state, alongside stream IDs, directions and channel configuration. This helps correlate the AudioDeviceID with Apple's USB audio service identity on OS versions where the documented UID form is available. The standalone C++ inventory already reports these identity/state fields.
- Corrected three status-string interpolation escapes in that Swift diagnostic immediately after source review. The latest type-check still needs a clean CI run; the prior run was cancelled by subsequent pushes before validation completed.

- **Consolidation follow-up:** the repository cleanup material has now been carried into this branch: the 15 pre-change source snapshots and historical progress RTF are retained under `research/archive/`, and the canonical 646-byte descriptor fixture is restored at `research/usb/mbox2_configuration_descriptor.bin`. The README and project goals now reflect the 25 December status and mandatory genuine 24-bit capture. DriverKit preparation/status documents are explicitly marked historical last-resort material.


## Offline PCM validation — 26 December 2026

The PCM conversion test now round-trips all 16,777,216 signed 24-bit sample values through float32 and packed S24_3BE. The test passed locally with C11, optimization enabled, and assertions enabled. This validates the conversion's full integer domain, including its low bits. It does not establish that the physical interface supplies valid 24-bit audio.

No hardware was accessed for this check. Live capture, playback, clock stability and Core Audio publication still require separate validation.

The fractional PCM cadence test also passed locally at 44.1 kHz over 8,000 hypothetical 125 µs intervals, checking the cumulative sample count at every interval. This arithmetic test makes no claim about the device's endpoint configuration.

Additional local tests passed for 4,096 changing four-channel capture frames and 4,096 stereo playback frames, checking channel order, low-bit values and playback sample timestamps.

The PCM conversion and cadence tests were also compiled with `xcrun clang` and `xcrun clang++` from Xcode 27.3 for `arm64` on the development laptop. Both native Mach-O executables passed. This validates these standalone tests only; no driver bundle was built or installed.

### Additional offline audio validation

- Added synthetic 997 Hz, 1733 Hz and 311 Hz signals plus a silent channel. The native arm64 test measured 142.07 dB conversion SNR and a maximum error of 8.94e-8 full scale against the synthetic reference.
- Deterministic ten-second buffering simulations passed at 44.1 and 48 kHz with 128-frame consumer blocks and occasional delayed wakeups. No overruns or underruns were observed in this simulation.
- Existing capture/playback ring unit and threaded stress tests passed when compiled natively with Xcode 27.3 command-line Clang.
- The single-thread benchmark measured median capture push/pop at 14.79 ns/frame and playback write/read at 11.82 ns/frame on this machine. These are local CPU measurements across five runs and do not measure end-to-end audio latency.
- Run `mbox2_pcm_buffer_benchmark` manually after building. Run the registered fidelity and timing tests through CTest.

### Connected-device observation

The local USB registry listed an Mbox 2. A read-only Core Audio device-list query returned zero devices in the execution environment. This does not establish whether the physical Mac publishes the Mbox streams. No audio was streamed, no configuration was changed, and no hardware fidelity or latency result is claimed. The read-only inventory tool is in `tools/mbox2-coreaudio-inventory.swift`.

### Companion app build attempt

The main branch's `project.xcproj` was not accepted by Xcode as a project file. A temporary, standard Xcode project was generated locally from the main-branch app sources for a native arm64 Debug build. Xcode reached compilation but failed to load the Observation and SwiftUI macro implementations in the execution environment. No app bundle was produced or installed. This was a baseline build attempt and does not validate the integrated PR's app.

### Follow-up on the connected Mac

A native arm64 Debug build of the main-branch companion app succeeded using a locally generated standard Xcode project, with signing disabled. The generated build used the main-branch source files and omitted the optional hardware image resource. The app was not installed or launched.

The read-only inventory, run in the normal host environment, found **Mbox 2** in Core Audio at 48 kHz with **0 input and 0 output channels**. The USB registry also listed Mbox 2. The earlier zero-device result came from the restricted execution environment. No audio was streamed or settings changed.

### Offline PCM level statistics

Added a non-real-time per-channel peak and RMS meter with clipped and non-finite sample counts. Native arm64 tests passed for silence, full-scale and over-range samples, non-finite values and counter exhaustion. The meter has no live device integration.


---

## 26 December 2026 — reconciled PCM and ABI-v2 XPC validation

- The PCM protocol suite passed on the reconciled branch in GitHub Actions. The run built the C/C++ targets and completed all 31 registered tests successfully.
- The XPC handoff test passed on an Apple Silicon macOS 15 runner. It created a 12,288-byte ABI-v2 region with a 128-byte header, 256-frame capture ring and 256-slot playback ring; the service validated the header, generation, channel counts, capacities, offsets and bounds.
- The client wrote stereo sample-time 1234 into the shared playback ring. The service read the exact samples, then wrote a four-channel capture frame. The client read back the exact four values. The run reported `service_map_result=0`, `service_playback_read=0`, `service_capture_write=0`, `shared_capture_ring_visible=yes` and `result=PASS`.
- This proves the same-user launchd/XPC memory-entry boundary can carry the project's real ABI-v2 ring structures in both directions. It does not prove that the sandboxed CoreAudio host can reach a per-user Mach service or that the mapping survives production service restarts.
- A focused bootstrap-namespace review found that the system domain is separate from per-user LaunchAgent domains. Background Music's working XPC precedent uses a system LaunchDaemon installed with `sudo` (although it drops to an unprivileged account), which conflicts with the project's no-privileged-helper rule.
- The Line 6 community driver provides a more relevant no-helper IPC precedent: a per-user LaunchAgent creates a named POSIX shared-memory ring, and its AudioServerPlugIn opens that ring directly without declaring an XPC Mach service. This is the leading no-privileged-helper candidate, but actual attachment from the CoreAudio host remains untested. See `research/coreaudiod-ipc-bootstrap-and-posix-shm-2026-12-26.md`.
- The companion-app build workflow's invalid YAML was traced to an unindented README heredoc. The heredoc is now correctly indented. Xcode 27.1 on macOS 27.0.1 built the complete app, verified the ad-hoc signature and uploaded the app bundle plus development DMG (Actions artifact 17884917224).
- No Mbox hardware was accessed and no physical USB operations were performed.
