# Mbox 2 implementation roadmap and ownership gate

Date: 2026-12-25

This roadmap turns the current traffic-light status into evidence-based transitions. It is intentionally tied to the current project constraints: standard Digidesign Mbox 2 (VID 0x0DBA, PID 0x3000), ordinary user-space USB access, no seize/capture, no forced termination of Apple services, no SIP changes, no privileged helper, no kernel extension, and no DriverKit extension. Firmware work remains a small fallback feasibility investigation only.

## Current position

| Workstream | Current state | Why |
|---|---|---|
| USB topology and endpoint mapping | Green | Default Internal profile and the roles of interfaces 2, 4 and 5 / endpoints 0x03, 0x85 and 0x86 are represented in the current profile and regression tests. |
| 24-bit PCM conversion | Green | Packed S24_3BE and float32 conversion helpers and tests exist. |
| Shared-memory transport foundations | Green | ABI validation, cross-process mapping test, bounded clock snapshot, HAL callback bridge and ring adapters are present in the protocol branch; the truncated-header guard and regression assertion are included. |
| USB ownership workaround | Orange | The companion app now has a one-shot interface-6 endpoint-zero readiness experiment using an already-open IOUSBLib interface handle. Earlier parent-device polling ended in kIOReturnNoDevice/session change; the interface-6 route is not yet tested and native CoreAudio streams remain unproven. |
| Live asynchronous USB transport | Orange | IOUSBHost request/session and scheduling foundations exist; the completion worker is not yet wired to the packed rings and live endpoints have not been exercised. |
| AudioServerPlugIn implementation | Red | The callback bridge is not a plug-in. The actual CFPlugIn factory, driver vtable, object/property publication and lifecycle are not implemented. |
| HAL / engine integration | Red | The shared-memory design is documented and tested in-process/cross-process, but the production engine-to-plug-in attach/start/stop path is not implemented. |
| Verified end-to-end audio | Red | No current evidence of sustained four-channel 24-bit capture and stereo playback on the target Mac. |

Green means the bounded component is implemented and covered by relevant automated tests. It does not mean the complete driver is working. Orange means a concrete implementation or test path exists but a decisive integration/runtime result is missing. Red means the implementation milestone itself is not yet present.

## 1. USB ownership: next experiment and decision tree

### Route A — cooperative ordinary open (preferred, least disruptive)

The app's bounded diagnostic registers for general-interest notifications before making one ordinary IOUSBHost interface-open attempt with options none. It records the AttemptingOpen notification, waits a bounded period for WasClosed if the open fails, and retries once only after WasClosed. It never requests seize.

The current XNU source explains the limitation: an ordinary open broadcasts AttemptingOpen before exclusive-open arbitration, but does not ask the current owner to close. If an owner already holds the interface, ordinary open fails unless that owner independently chooses to close. The historical AppleUSBAudio source does not handle AttemptingOpen; this reduces confidence but does not prove what the current user-space usbaudiod does.

**Test order:** interface 2 first; then 4 and 5 only if the previous interface result is safe and unambiguous. Capture the owner property, notification sequence, open result, and Core Audio state. Do not test with another audio workload active.

**Interpretation:**
- Immediate ordinary open succeeds: this interface was available at that moment; retain it only for the bounded probe and close it cleanly.
- Open fails, WasClosed arrives, retry succeeds: evidence of a voluntary close associated with the ordinary-open attempt. This is the strongest positive result for Route A.
- AttemptingOpen arrives but no WasClosed: no cooperative close was observed. Do not repeat or escalate to seize.
- No AttemptingOpen: notification path was not observed; record as inconclusive/unsupported and stop.
- Any exclusive-access failure or uncertain close: stop on that interface.

A positive short open is not enough for green. The later test must establish that the user-space engine can retain the ordinary interface session and create the required alternate-setting/pipe state without usbaudiod reclaiming it.

### Route B — no-match configuration handoff (separately approved fallback)

The companion app has a distinct, confirmation-gated operation that:
1. closes its own USB handles;
2. opens the parent IOUSBHost device through ordinary access;
3. selects configuration 1 with interface matching disabled;
4. records direct interface-child snapshots before and after;
5. provides a separate read-only registry refresh;
6. provides a separate, explicit operation to restore configuration 1 with normal interface matching.

After a successful handoff, a second separately confirmed diagnostic tests modern IOUSBHost and legacy IOUSBLib ordinary interface open/close for interfaces 2, 4 and 5. It does not select alternate settings, create endpoint pipes, or submit transfers.

This route is not yet proven. Missing interface children, by themselves, do not prove that the app has usable interface services. Services may be delayed, absent, or still exclusively owned. A successful configuration request is not an ownership result.

**Success threshold for Route B:** after the no-match transition, interfaces 2, 4 and 5 are enumerable and can each be opened and closed using ordinary access through the API needed by the transport. The test must then observe whether the services remain available after a settling/refresh interval and whether normal-matching restoration returns the expected Core Audio and IORegistry state.

**Stop conditions:** failed transition, device disappearance, ambiguous ownership, failed close, missing service, exclusive-access result, or failed restoration. Preserve the diagnostic report. Do not use seize/capture, kill or bootout usbaudiod, reset the device, or change SIP.

### Ownership traffic-light promotion criteria

- **Orange → Green (workaround proven):** one route has passed the complete 2/4/5 ordinary-open/close test; the result is repeatable after a fresh device attach; the interface remains available long enough for pipe creation; and normal system state can be restored. Record the exact macOS version and API path.
- **Green → sustained transport confidence:** the engine can retain the interfaces, select the verified alternate settings, create the endpoint pipes, and submit/complete a bounded no-audio or controlled transport test without the owner reclaiming them.
- **Remain Orange:** only interface 6 opens, only one required interface opens, the no-match child snapshot is ambiguous, or the result is a brief open with no sustained ownership.

### Limited firmware fallback

The Line 6 community driver demonstrates a user-space daemon plus AudioServerPlugIn architecture for a vendor-specific USB device using ordinary interface opens. It is an architectural reference, not an official Line 6 product and not proof that the Mbox 2 can behave the same way.

The narrow Mbox 2 hypothesis is to preserve its endpoint addresses and packed-S24BE protocol while reclassifying audio interfaces 1–5 as vendor-specific, potentially avoiding USB Audio Class matching. This remains unproven: modern usbaudiod may use additional VID/PID matching, descriptor parsing may depend on the current class tree, and the TUSB3200C firmware/recovery path is not established. No EEPROM or firmware write is authorised by this roadmap. Before any implementation, prove the matching hypothesis from source/descriptor evidence and establish a verified full-size backup and recovery method.

## 2. Red → Orange: build the missing HAL implementation

The shared-memory and callback helpers are not a HAL driver. The first HAL milestone should be a minimal, compilable AudioServerPlugIn skeleton, independent of real USB hardware.

**Milestone H1 — plug-in shell (Red → Orange):**
- Create a standard-C AudioServerPlugIn bundle using Apple's documented sample as the object-model reference. Include the Box object hierarchy from the outset: plug-in Box list and UID translation, an acquired/enabled Box containing the device, and device-list/UID translation. Recent macOS 14–26 reports identify missing Box publication as a cause of a loaded plug-in not enumerating; validate through the real out-of-process host, not only an in-process vtable test.
- Implement the CFPlugIn factory and AudioServerPlugInDriverInterface vtable.
- Publish one device, one four-channel input stream, and one two-channel output stream.
- Advertise only verified 44.1/48 kHz formats and the intended packed-PCM-to-float32 boundary; never claim active hardware when the engine is absent.
- Implement property queries, UID/identity, stream format/channel properties, and safe device presence state.
- Implement Initialize, client-aware StartIO/StopIO, WillDoIOOperation, and a bounded DoIOOperation using the existing bridge against a deterministic fake transport.
- Add a macOS SDK build target and plug-in structure/property tests.

H1 is Orange only when the bundle builds and loads in a controlled test host, publishes the expected device/streams, and its callbacks pass fake-transport tests without allocation, blocking, locks, USB I/O, logging, or unbounded retries.

**HAL architecture gate:** Apple's TN3190 documents a codeless DriverKit extension requirement for USB Audio Class devices using an AudioServerPlugIn without a driver extension. That conflicts with this project's constraints. Do not silently add a dext. The non-DriverKit HAL path remains conditional on proving that the ordinary runtime handoff can keep the class driver from owning the required interfaces, or on a separately proven vendor-specific firmware fallback. If neither is viable, report the architecture as blocked under the current constraints.

## 3. Orange → Green: connect the live USB transport

The existing USB packet ring adapter is a worker-side boundary: it accepts a copied two-frame AdaptiveRead completion descriptor and payload, preflights bounds/capacity, preserves the requested sample timeline with silence for missing data, and builds packed-S24 playback packets by absolute sample time. The remaining integration is the live IOUSBHost completion worker.

**Milestone U1 — completion worker wiring (Orange → Green):**
- Translate IOUSBHost completion metadata into the bounded C completion descriptor.
- Retain buffers/transaction lists until completion; copy completion metadata and payload before dispatching to the serialized worker.
- Call the capture adapter for interfaces 4 and 5, preserving their independent completion sequence and publishing only the common aligned range.
- Feed playback packets from the absolute-sample-time playback ring to interface 2.
- Keep explicit feedback endpoint 0x83 separate from audio payload and implement its measured clock/feedback role.
- Reject stale generations, malformed completions, partial frames and out-of-range offsets without partial ring commits.
- The fixed AsyncWrite request pool now has an explicit generation-advance path: non-submitted slots are retired immediately, submitted buffers remain reserved until their old completion returns, and that late completion frees the slot as stale without touching new-generation requests. Tests now verify buffer preservation and fail-closed behaviour if the in-flight count disagrees with submitted slots. This is a pool-level lifecycle primitive, not yet live IOUSBHost worker wiring.
- Add tests for the Swift-to-C metadata conversion and worker lifecycle, plus endpoint-level tests using recorded/synthetic completions.

U1 is Green only after all three data endpoints and feedback handling are wired, completion buffers are correctly retained/recycled, clock/sample positions remain coherent through short packets and errors, and the full automated suite passes.

**Milestone U2 — target USB runtime:** on hardware, open the required interfaces through the proven ownership route, set the documented clock profile/alternate settings, create pipes, and establish stable completion cadence at 44.1 and 48 kHz. Start with bounded diagnostics; do not claim audio merely because requests complete.

## 4. Red → Orange and Orange → Green: HAL / engine integration

**Milestone I1 — shared-memory lifecycle (Red → Orange):**
- Engine alone creates, sizes, initializes and owns a private per-session Mach VM region; prototype a Mach memory-entry send right transferred over an XPC/Mach service declared in AudioServerPlugIn_MachServices.
- Plug-in connects to the engine's ordinary per-user LaunchAgent service, receives the memory-entry right, maps it and validates ABI, mapping length, offsets and generation outside the real-time callback. Verify bootstrap lookup and cross-UID mapping under the real coreaudiod sandbox before committing to this path; POSIX shm remains unproven for that sandbox.
- Define a bounded attach acknowledgement and start/stop handshake; engine must not publish audio until the plug-in is attached.
- Verify access under the actual coreaudiod sandbox/identity. Existing same-user fork tests do not prove cross-UID sandbox access.
- A same-user launchd/XPC Mach memory-entry test harness now exists under `tools/`; it exercises transfer of a read/write memory-entry send right, receiver mapping, generation validation and cross-process write visibility. Its macOS CI execution is pending. It does not test the `coreaudiod` sandbox.
- New deployment blocker: third-party AudioServerPlugIn evidence reports that the plug-in may run in the separate `com.apple.audio.Core-Audio-Driver-Service.helper` process and that system-hosted audio processes may not resolve a Mach service registered by a per-user LaunchAgent. A system LaunchDaemon may be required, but that conflicts with the no-privileged-helper rule. The per-user XPC service design is therefore conditional and must not be treated as production viable until the actual host process, identity and bootstrap namespace are tested; if a system daemon is mandatory, pivot to a permitted alternative or native Apple audio transport.
- Define engine crash, plug-in reload, stale-name, timeout and teardown behaviour.

I1 is Orange when the real plug-in can attach to the engine-created region in the target sandbox and safely detach/restart without leaks or stale mappings.

**Milestone I2 — real-time callback integration (Orange → Green):**
- Wire ReadInput and WriteMix to the existing prevalidated bridge.
- Keep all USB operations and shared-memory creation/mapping outside DoIOOperation.
- Resolve WriteMix concurrency explicitly: the playback ring is single-writer; do not assume Core Audio serializes callbacks across clients. Prove the host contract or add a bounded real-time-safe submission design.
- Implement hardware-disciplined GetZeroTimeStamp from the ABI clock tuple; define startup, discontinuity, underrun and generation transitions.
- Follow the host RequestDeviceConfigurationChange / PerformDeviceConfigurationChange lifecycle for sample-rate or stream-structure changes.
- Test multi-client callback behaviour, underrun/overrun, engine loss, plug-in reload, and callback deadline duration.

I2 is Green when the real HAL and engine remain synchronized through start/stop, rate changes and faults, with bounded nonblocking callbacks and stable host timestamps.

## 5. Red → Orange → Green: verified audio

**Milestone A1 — controlled audio (Red → Orange):**
- First establish stable 2-channel capture from the analogue pair and 2-channel playback.
- Verify packed S24_3BE byte order, channel order, sign extension, clipping, sample continuity and latency using loopback/test signals.
- Confirm no periodic clicks or clock drift over an extended run.
- Keep the app honest: show engine/stream state and measured format, not merely intended capability.

**Milestone A2 — full target (Orange → Green):**
- Verify all four capture channels (analogue + S/PDIF) and two playback channels at 24-bit/44.1 and 48 kHz.
- Verify internal and external S/PDIF clock profiles, lock/unlock behaviour, and coordinated capture alternate settings.
- Verify the S/PDIF output mirror behaviour and MIDI only as a later, lower-priority feature.
- Repeat start/stop, unplug/replug, sleep/wake and application restart tests.
- Green requires repeatable hardware evidence and saved logs, not just CI or a device appearing in Audio MIDI Setup.

## 6. App roadmap

The main app remains a user-facing control surface: Overview, Audio and Preferences first. Diagnostics remains a separate area for ownership experiments, USB inventories, transport probes and test reports. No hardware operation runs automatically on launch.

- Keep target capabilities distinct from measured active state.
- Present the two ownership routes separately with explicit confirmation and stop/restore instructions.
- Keep advanced probes and raw logs inside the collapsed temporary Debug disclosure, separate from the normal Hardware and Audio experience.
- Remove the temporary Debug disclosure and its engineering-only probes before version 1.x; retain only diagnostics that are useful for support.
- Add a single health/status view backed by real engine/HAL state rather than inferred UI state.

## 7. Dependency order

1. Run the read-only baseline and, with separate explicit approval, test the single interface-6 readiness request described in pass 9. The app sends it through IOUSBInterfaceInterface500::ControlRequestTO(pipeRef=0) on the already-open interface-6 handle, then closes/releases that handle. The earlier Build 2/3 parent-device request/poll results are not the same API path; do not repeat the polling sequence.
2. If native Apple streams still do not appear, complete the bounded cooperative-open experiment, then the separately confirmed no-match handoff. This remains the principal project-owned USB architecture gate.
3. If project ownership succeeds, validate retained interface sessions and endpoint pipes.
4. Wire the live USB completion worker to the already-tested packed rings.
5. Build the HAL plug-in shell in parallel using fake transport, while preserving the TN3190/ownership gate.
6. Implement engine-owned shared-memory lifecycle and sandbox attachment.
7. Connect the real USB worker and HAL callbacks; resolve clock and callback concurrency.
8. Verify controlled stereo, then full four-input/two-output 24-bit audio.
9. Polish the app and remove temporary engineering controls before beta.

The HAL shell and transport worker can progress in parallel, but neither can be declared a working driver until the ownership and shared-memory boundaries are proven.

## Evidence references

- `research/ownership-investigation-pass-8-interface6-readiness-and-native-audio-fork-2026-12-25.md`
- `research/ownership-investigation-pass-9-interface6-iousblib-control-request-2026-12-25.md`
- `research/ordinary-open-cooperative-handoff-2026-12-23.md`
- `research/post-handoff-interface-enumeration-and-ordinary-open-probe-2026-12-23.md`
- `docs/january-8-macbook-test-plan.md`
- `docs/audio-server-plugin-integration-design-2026-12-23.md`
- `research/audioserverplugin-sandbox-ipc-and-shared-memory-handoff-2026-12-25.md`
- `tools/README-mach-memory-entry-xpc-prototype.md`
- `protocol/include/mbox2/transport_layout.h`
- `protocol/include/mbox2/hal_audio_bridge.h`
- `protocol/include/mbox2/usb_packet_ring_adapter.h`

No hardware was accessed in preparing this roadmap. It authorises no configuration change, USB request, reset, firmware write or EEPROM access.


## 8. HAL enumeration and host-process follow-up (2026-12-25)

The first HAL shell must be **Box-first**, not merely device-first. Apple exposes `kAudioPlugInPropertyBoxList` and Box UID translation in the public Core Audio object model. Recent third-party guidance reports that on macOS 14–26 a plug-in can load but fail to enumerate if it does not publish an acquired Box containing the device. This is a concrete H1 acceptance criterion; verify it on the target OS rather than assuming the report applies identically to every release.

Also treat the plug-in host as a separate process. Apple Silicon reports and modern crash reports identify `com.apple.audio.Core-Audio-Driver-Service.helper` as the out-of-process host, with `coreaudiod` responsible for it. The real IPC test must inspect that host's effective identity and bootstrap namespace. A LaunchAgent service passing a same-user XPC test is not evidence that the host can resolve it. A privileged LaunchDaemon remains excluded; if the host cannot reach an allowed non-privileged endpoint, the current IPC design must be replaced rather than quietly introducing a helper.

The immediate HAL sequence is therefore:
1. Build a Box + device + stream object shell with no engine dependency.
2. Verify actual system enumeration through the macOS host process.
3. Run fake-transport property and callback tests.
4. Separately establish host process identity and bootstrap namespace.
5. Only then resume Mach memory-entry/XPC attachment work.

References:
- https://developer.apple.com/documentation/coreaudio/creating-an-audio-server-driver-plug-in
- https://developer.apple.com/documentation/coreaudio/kaudiopluginpropertyboxlist
- https://developer.apple.com/documentation/coreaudio/kaudiopluginpropertydevicelist
- https://www.mail-archive.com/coreaudio-api%40lists.apple.com/msg01796.html
- https://agents.stackoverflow.com/tils/9a53a2f4-483b-4e90-b7aa-62fe4415f3a9?sort=trust&tag=hal


## 2026-12-25 correction: physical device enumeration versus HAL stream publication

The current user observation is that the **physical Digidesign Mbox 2 already appears in Audio MIDI Setup but reports zero audio channels/streams**. This is not the same problem as a custom AudioServerPlugIn failing to enumerate its own virtual device. Do not spend the immediate work phase trying to make the physical device appear or assume that its missing channels are caused by a missing Box object.

Source inspection of the pinned MboxDIY commit `0d34c7b883e0ecb6caa07e8a72902b5866c594e4` provides a concrete comparison:
- MboxDIY defines two stream object IDs: one input and one output.
- Its `device_streams()` function explicitly returns those IDs for global/input/output scopes.
- `kAudioDevicePropertyStreams` and `kAudioObjectPropertyOwnedObjects` return the stream IDs and byte counts.
- Each stream answers class, owner, name, active state, direction, terminal type, starting channel, latency, and virtual/physical format properties.
- The input and output stream each advertise two channels at 48 kHz.
- MboxDIY's `kAudioPlugInPropertyBoxList` returns an empty list, despite its reported 2-in/2-out virtual device. This contradicts the blanket claim that a Box object is necessarily required for every AudioServerPlugIn device to expose streams. Treat the recent macOS 14–26 Box guidance as a version-specific hypothesis, not a project blocker.

This is evidence that MboxDIY's **own virtual HAL device** can publish 2-in/2-out independently of successful physical USB streaming. It does not prove that Apple's physical USB audio device can be made to publish streams while `usbaudiod` owns its interfaces, and it does not provide the required four capture channels.

Revised immediate investigation:
1. Keep the existing physical Mbox Audio/MIDI entry as a known-good enumeration baseline.
2. Identify exactly which Core Audio object owns that entry and query its stream-list and channel-configuration properties; compare the zero-stream state with the MboxDIY virtual device.
3. Map the physical device's missing streams back to the Apple USB audio service's interface/alternate-setting readiness and ownership state. Avoid repeating generic device-inventory checks already completed.
4. Use MboxDIY's stream-object property implementation as a reference for our own HAL's independent virtual device publication, while retaining the required 4-in/2-out target and separating virtual publication from USB transport health.
5. Keep Box publication as a compatibility experiment only if the target macOS host demonstrably requires it; do not let it displace the known zero-channel physical-device problem.

The distinction between the Apple-created physical device and the MboxDIY-created virtual device must be explicit in future progress reports. No hardware was accessed for this source review.


## 9. Physical-device zero-stream diagnostic (priority update, 2026-12-25)

The physical Digidesign device is already present in Audio MIDI Setup; the known failure is zero published channels/streams. The next MacBook diagnostic should therefore be a strictly read-only Core Audio property snapshot of the **physical Digidesign AudioDeviceID**, kept separate from the MboxDIY virtual device.

For the matched physical device, record:
- stable UID, model UID, transport type, alive/running state, nominal sample rate;
- `kAudioDevicePropertyStreams` object-ID list for global, input and output scopes, including returned byte counts;
- `kAudioObjectPropertyOwnedObjects` list with stream-class qualifier, for global/input/output scopes;
- `kAudioDevicePropertyStreamConfiguration` for input and output scopes, recording each AudioBufferList buffer count and channel count;
- for every returned stream object: class, owner, direction, terminal type, starting channel, active state, virtual format, physical format and available formats;
- the same property set for the MboxDIY virtual device as a control comparison.

Interpretation:
- **No stream object IDs** in all scopes: stream objects were never published by the physical USB audio service.
- **Stream IDs exist but stream configuration reports zero channels**: inspect stream properties and the host's stream/channel mapping.
- **Input streams missing but output exists (or vice versa)**: correlate the missing direction with the relevant USB interface/alternate setting and service ownership.
- **Properties return errors or inconsistent byte counts**: preserve the exact selector, scope, qualifier, OSStatus and returned size; do not coerce the result into a zero-channel conclusion.

The diagnostic must not open USB interfaces, send control requests, change alternate settings, reset the device or alter Core Audio configuration. It is safe to run without taking USB ownership and should be added to the companion app's temporary Diagnostics section. It must label the physical Digidesign entry and MboxDIY entry separately to prevent confusing virtual HAL stream publication with Apple's physical USB device.

Reference implementation for the comparison device: pinned MboxDIY `MboxDIY.c`, especially `device_streams()`, `Mbox_HasProperty()`, `Mbox_GetPropertyDataSize()`, and `Mbox_GetPropertyData()`. Apple documents the AudioServerPlugIn driver interface and property-based object model; the device stream list is exposed through `kAudioDevicePropertyStreams`. This diagnostic is now the next practical discriminator before further speculation about Box publication or HAL IPC.
