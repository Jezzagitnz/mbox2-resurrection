# Alternative integrated Mbox 2 driver design

**Date:** 18 December 2026  
**Status:** Architecture proposal — design only; no hardware I/O or executable driver implementation  
**Base:** `mbox2-matt-integration` at `e75476169f21a275332aa3650e96173a77aaa7bc`  
**Target:** Standard Digidesign Mbox 2, VID `0x0dba`, PID `0x3000`, revision `0x0138`

This proposal builds on the existing Mbox 2 control application and protocol research, the reusable architecture and scheduling patterns in Matt Housley's Eleven Rack driver, and the USB/CoreAudio implementation lessons from MboxDIY v1.1. It is not a proposal to install MboxDIY, copy its hardware protocol, or replace the existing app with a separate experimental product.

No USB requests, interface opens, configuration changes, resets, service manipulation, or hardware tests are authorised by this document.

## 1. Executive design decision

Develop one integrated Mbox 2 product with three cooperating components:

1. **Mbox 2 Control App** — retain the existing SwiftUI application, its device presentation, configuration UI, diagnostics and user-facing status. It supervises the engine and presents the engine's reported state. It is not a second USB owner.
2. **Mbox 2 Hardware Engine** — a separate ordinary user-space process. It is the sole owner of the Mbox USB device/interface sessions, performs the Mbox-specific startup protocol, schedules USB isochronous transfers, maintains the hardware sample timeline, and moves native Mbox PCM.
3. **Mbox 2 CoreAudio Plug-in** — an AudioServerPlugIn that publishes the Mbox device and its streams. It has no USB implementation. Its real-time I/O callbacks access only a pre-established, bounded audio transport and never wait for USB, a process launch, or synchronous IPC.

A small shared protocol/transport library defines the engine lifecycle, control/status messages, stream format and audio-buffer ABI. The control app and HAL must not duplicate hardware protocol logic.

The initial hardware target is the original driver's default **Internal clock** configuration: two playback channels and four capture channels, subject to the explicit modern USB ownership gate in section 4. The hardware-facing PCM path remains packed 24-bit. No float32 conversion is required for the first engine milestone; any CoreAudio client-format conversion is a later, separately measured boundary decision.

## 2. Corrected Mbox 2 audio topology

The latest static analysis in this branch resolves an earlier source contradiction. Do not use the old Swift topology model as the authoritative map.

### Default standard-Mbox-2 configuration

The original Mavericks driver uses preference defaults of Internal clock (value 0) and AC3 output disabled. Its enabled-interface mask is `0x34`, which enables interfaces 2, 4 and 5 and disables interface 3. The original engine derives two output channels and four input channels for the standard device type.

| Function | Interface | Default alternate | Endpoint | Role |
|---|---:|---:|---:|---|
| Playback | 2 | 3 | `0x03` OUT | Stereo audio data; original default path uses `AsyncWrite` |
| Playback feedback | 2 | 3 | `0x83` IN | Feedback endpoint used by asynchronous playback; not an audio channel |
| Capture pair A | 4 | 3 | `0x85` IN | Stereo capture; original default path uses `AdaptiveRead` |
| Capture pair B | 5 | 3 | `0x86` IN | Second stereo capture pair; original default path uses `AdaptiveRead` |
| Alternate playback path | 3 | Not enabled by default | Descriptor has alt 6 | AC3 path unresolved; exclude |

The 646-byte captured configuration descriptor and the original driver's `kStreamInterface` / `kAltInfo` analysis are the basis for the interface and alternate-setting facts. The endpoint table in `protocol/include/mbox2/engine_boot_sequence.hpp` currently records the default alt-3 endpoint addresses and maximum packet sizes.

**Important correction:** Linux's Mbox 2 quirk uses interfaces 2 and 4 at alternate setting 2. The original driver's analysis establishes that alt 2 corresponds to the S/PDIF clock preference, while alt 3 is the default Internal-clock selection. Linux is valuable independent evidence for a simpler stereo 24-bit path, but its alt-2/two-channel topology is not a substitute for the original driver's default four-input mode.

Interface 6 is separate from the default audio transport. Treat it as MIDI/auxiliary functionality, not as an audio endpoint. Do not make the unknown purpose of every interface-6 endpoint a prerequisite for the first audio engine.

### Capture channel mapping

The intended device capability is four capture channels: two analogue inputs and two S/PDIF inputs. The original driver exposes four input channels using interfaces 4 and 5. The exact mapping of each pair to analogue versus S/PDIF, and any source-selection/clock coupling, must be confirmed from the original driver's routing/control evidence before channel labels or input-selection controls are finalised.

The two capture interfaces must be scheduled against one common hardware sample timeline. The HAL must not publish a four-channel frame as complete until both stereo pairs for that time range are accounted for. Missing data must produce an explicit discontinuity/underrun policy, not a silently misaligned four-channel frame.

### Sample rate and wire representation

- Initial implementation target: 48 kHz, Internal clock, alt 3.
- The original driver contains 44.1 and 48 kHz rate evidence; Linux/MboxDIY use 48 kHz. Add 44.1 kHz only after the exact endpoint setup and cadence are validated.
- The Mbox wire format is packed 24-bit. Confirm byte order and signed sample interpretation against original-driver evidence before writing conversion code.
- The endpoint maximum packet size is a capacity bound, not a packet-size recipe. Compute per-frame payloads from the validated full-speed cadence and actual endpoint descriptors.
- The original engine's `CommonConfigureSteps()` first applies alternate zero across the four stream-interface services, then applies the selected alternate to enabled interfaces. For the default profile this means alt 3 on interfaces 2, 4 and 5, while interface 3 remains at alt 0. Whether a modern implementation must open interface 3 to verify/set alt 0, or can safely confirm it is already there without opening it, remains an ownership/configuration question.
- The original endpoint sample-rate operation is a USB Audio Class endpoint `SET_CUR`: `bmRequestType=0x22`, `bRequest=0x01`, `wValue=0x0100`, three-byte little-endian rate payload (`80 BB 00` at 48 kHz), and `wIndex` set to the data endpoint address. The default active data endpoints are `0x03`, `0x85` and `0x86`; do not send this request to feedback endpoint `0x83`. The original driver also contains a corresponding endpoint `GET_CUR` readback path.
- The playback feedback endpoint must be modelled separately from the playback data endpoint.

## 3. What to reuse from each implementation

### Matt Housley's Eleven Rack driver — architecture and real-time patterns

Reuse selectively:

- Separate user-space USB engine from AudioServerPlugIn.
- App-owned engine supervision and clear process lifecycle.
- Shared-memory audio data path, with a separate control/status plane.
- Explicit asynchronous isochronous request pools and callback ownership.
- Per-frame completion accounting and bounded re-arm/recovery.
- Time-addressed playback rather than assuming a simple FIFO is sufficient for CoreAudio multi-client WriteMix scheduling.
- Read-only ring observation for diagnostics and metering.

Do **not** copy Eleven Rack-specific USB identifiers, endpoint addresses, channel counts, packet layouts, sample rates, clock protocol, high-speed 125-microsecond microframe assumptions, request-pool sizing, frame-list constants, or device recovery commands. The Eleven Rack is high-speed; Mbox 2 is full-speed with 1 ms USB frames.

Do not copy `USBDeviceOpenSeize`, forced ownership, or reset/re-enumeration recovery. Those are explicitly outside the Mbox 2 project's security and reliability constraints. Preserve Matt's MIT copyright and licence notices for any code that is later copied or substantially adapted.

### MboxDIY v1.1 — CoreAudio and USB reference

Reuse as a reference for:

- AudioServerPlugIn object/property/stream scaffolding.
- A concrete modern IOUSBLib asynchronous isochronous implementation to compare against.
- USB frame-based timing ideas and transfer completion handling.
- Packed 24-bit USB sample handling.
- Practical build and diagnostic ideas.

Do not use its startup path unchanged. Its Linux-style `C0/85` request is an 18-byte status query (`wIndex=0`, `wLength=18`), not the original Mavericks one-byte request. Its code proceeds after failing to receive READY, does not consistently check transfer results/lengths, and does not verify all endpoint-rate operations. Its audio path is stereo capture/playback using interfaces 4 and 2, so it does not implement the original driver's four-input topology. Its helper terminates Apple's `usbaudiod`; its separate probe includes a seize fallback. Neither workaround is acceptable.

MboxDIY's published 32-bit float CoreAudio client format does not change the fact that the USB transport is packed 24-bit. The first Mbox engine should not adopt float32 conversion merely because the reference implementation uses it.

Preserve the upstream MboxDIY MIT notice for any future adapted source. Do not import its installer, LaunchDaemon helper, or seize-capable probe.

### Existing Mbox 2 code — preserve and correct

Keep the existing control app and its device identity/UI foundations. Keep the pure protocol helpers, full-speed cadence arithmetic, lifecycle models and shared-transport research as scaffolding where their assumptions remain valid.

The current Swift `Mbox2AudioStreamTopology` assignments and the old `[2,4,5]` diagnostic open list are not the final topology. Reconcile or replace those models with the original-driver default map: playback interface 2, capture interfaces 4 and 5, interface 3 disabled. Keep interface 6 separate.

The current Swift buffer-pool type is a lifecycle/testing model, not a real-time ring. The current float32 shared-memory ABI is a draft, not a frozen requirement. Review its process-sharing and memory-order assumptions before implementing it.

## 4. Hard platform gate: ordinary USB ownership

This is the largest unresolved implementation gate.

Modern macOS evidence shows Apple's `usbaudiod` associated with Mbox interfaces 1–5. Ordinary opens of the required audio interfaces have previously encountered exclusive ownership. Interface 6 ordinary access does not prove that interfaces 2, 4 and 5 are available.

The replacement may proceed only if the required audio interfaces can be accessed through a supported, ordinary, non-forcing ownership path. Before any stream implementation is tested against hardware, this gate must have a documented answer.

Prohibited workarounds:

- `USBDeviceOpenSeize` / `USBInterfaceOpenSeize` or equivalent forced capture.
- Sending SIGTERM to `usbaudiod`, repeatedly restarting it, or otherwise evicting Apple's audio service.
- Disabling SIP, changing Startup Security, installing a kernel extension, or requiring DriverKit entitlements.
- Unbounded retries, resets or re-enumeration used to obtain ownership.

If ordinary access is denied, the engine must report a specific ownership-conflict state and stop. Do not build a driver that only works by racing or disrupting Apple's service. Investigate a supported matching/ownership route separately; if none exists, record that as a platform limitation rather than bypassing it.

### CoreAudio publication and hardware transport are separate

MboxDIY v1.1 is direct evidence that an AudioServerPlugIn can publish an Mbox-named CoreAudio device with input/output streams, channels and a client-facing format even when its hardware path is not working. Its plug-in advertises the device topology independently of successful USB capture/playback. The user's test confirmed that the MboxDIY device and its 2-in/2-out streams appeared in Audio MIDI Setup, while its logs showed interface acquisition failures and no READY response. This is a useful precedent for the replacement's HAL publication layer, not evidence of working audio.

Preserve that separation in the product state model. The HAL should be able to publish a stable device and intended stream topology while the engine reports unavailable/faulted. The control app and CoreAudio clients must be able to distinguish:
- **Device published** — HAL device and stream objects exist.
- **Hardware detected** — the physical Mbox identity is present.
- **Hardware initialised** — the required startup/configuration sequence succeeded.
- **Audio transport running** — required USB transfers are active and completing.
- **Audio healthy** — capture/playback samples and timestamps are progressing within defined limits.

A published four-input/two-output topology is a capability declaration, not proof that all four inputs or either output currently carry audio. Keep the stream objects stable if the engine temporarily faults; report the fault through status and deliver the documented silence/discontinuity behaviour rather than withdrawing/recreating the device on every failed USB start.

### Non-invasive CoreAudio-client fallback

There is a separate possible route: the engine could act as a normal CoreAudio client of streams published by Apple's USB Audio class driver, rather than opening USB interfaces itself. This is viable only if Apple's device publishes usable streams with the required channel count and formats. The saved Mbox inventory reported zero usable streams, so this route is not presently demonstrated. If revisited, the Mac-side check should be read-only: inspect stream direction, channel counts, formats and rates. Do not create/start an IOProc or change properties during that inventory.

### Apple USB ownership restriction

Apple TN3190 says an AudioServerPlugIn without a dext must provide/install a **codeless dext** to set `InhibitAudioClassDriver`; otherwise Apple's USB Audio class driver can load and provide the device's audio services. This is specifically relevant to an implementation that needs to take direct control of the USB Audio interfaces. It does **not** prevent a HAL plug-in from publishing a virtual device/streams, as MboxDIY demonstrates. Nor does the existence of a HAL device by itself prove that the plug-in has exclusive or usable access to the physical USB interfaces.

The Mbox's interfaces 1–5 are standard USB Audio Control/Streaming interfaces, and saved modern evidence shows Apple's `usbaudiod` owning them. The TN3190 mechanism is Apple's documented way to inhibit the class driver for a USB-audio-device design; it is not a mechanism the current project can silently assume is available. Project constraints currently exclude DriverKit/dext installation and security changes. Therefore the unresolved restriction is specifically the **direct USB hardware-engine path**, not CoreAudio device publication.

**Go/no-go statement:** keep developing and testing the HAL publication layer, control-app status model, transport ABI and host-independent engine logic. Do not begin hardware-dependent raw-USB streaming implementation until there is a supported ordinary access path. If the Apple-published CoreAudio streams have no usable channels, the normal-client fallback is closed; if direct USB access still requires a dext and that remains excluded, the raw-USB engine is blocked under current constraints. Do not work around either condition with USB retries, seize, or terminating Apple's service.

Apple source: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations — section “InhibitAudioClassDriver”.

The current evidence therefore establishes that CoreAudio publication is feasible, but does not establish a supported path to real Mbox USB audio transport. These are separate milestones and must be tracked separately.

Also distinguish the original kernel driver's `UsbRematchInterface` (IOService registration/matching) from a modern user-space interface open. They are not equivalent operations. Configuration 1 is already active in the saved modern host evidence; do not replay legacy `SetConfiguration(1)` or re-enumeration automatically.

## 5. Process and API boundaries

### Control app

The existing SwiftUI app remains the user's single control surface. It should:

- Display device presence, engine state, active format, channel availability and useful diagnostics.
- Supervise/start/stop the bundled engine through a defined process or service lifecycle.
- Send non-real-time configuration requests and display acknowledged results.
- Read status snapshots and meters without consuming the audio rings.
- Keep preview-only controls visibly distinct from confirmed hardware controls.
- Never open audio USB interfaces or schedule isochronous transfers itself.

The exact engine launch model (app-supervised child, LaunchAgent, or another supported mechanism) remains a packaging/lifecycle decision. Do not create a privileged helper or root LaunchDaemon by default.

### Hardware engine

The engine owns:

- Device discovery and identity/revision validation.
- One ordinary device session and the required ordinary interface sessions.
- A typed, evidence-backed device startup protocol.
- Alternate-setting and endpoint-rate configuration after ownership is established.
- Isochronous playback, feedback and both capture-pair paths.
- USB frame/sample-time mapping, packet accounting and bounded recovery.
- The shared audio transport producer/consumer roles.
- Engine state, generation and diagnostic counters.

No second process may independently open or configure the same interfaces.

### AudioServerPlugIn

The plug-in owns only the CoreAudio-facing device model:

- Stable device/stream identity and channel layout.
- Supported sample-rate and stream-format publication.
- Device timestamps and CoreAudio lifecycle callbacks.
- Real-time movement of frames through an already-attached shared transport.
- Silence/empty capture and a clear unavailable state when the engine is absent, stale or faulted.

It must not call the client HAL API from inside the plug-in, open USB, create or map shared memory in a real-time callback, launch the engine, perform blocking IPC, log synchronously, or wait for an engine response inside `DoIOOperation`.

Apple's AudioServerPlugIn contract allows a declared Mach service for plug-in communication, but that does not by itself settle the shared-memory mapping mechanism or sandbox permissions. Use a non-real-time control channel (Mach/XPC or another validated mechanism) for attach, start, stop, format and status negotiation. Pre-establish and validate the audio mapping before I/O starts. The exact Mach service declaration, launch/bootstrap arrangement, mapping mechanism and sandbox behaviour must be proven on the target macOS release before committing to a deployment design.

### Shared audio transport

The data plane must be independent of synchronous IPC. Use a fixed-layout, versioned, pointer-free ABI with:

- Magic, ABI version, region size and generation.
- Explicit sample rate and active channel counts.
- Monotonic frame counters and absolute hardware sample time.
- Separate capture and playback regions.
- Explicit overrun, underrun, stale-generation and discontinuity counters.
- Acquire/release publication rules with validated cross-process semantics.

A generation changes when the engine stops/restarts or stream format changes. The HAL must reject stale generations and must never consume a partially initialised mapping.

**Do not freeze the current float32 ABI yet.** First prove the Mbox packed-24-bit transport and the CoreAudio stream format needed by the plug-in. Prefer a native 24-bit path for the first working milestone. If CoreAudio compatibility later requires conversion, place it at a clearly defined boundary and test it independently; do not make float32 conversion a prerequisite for proving USB transport.

## 6. Device and stream lifecycle

Use an explicit state machine shared by tests and the engine:

`STOPPED → STARTING → RUNNING → STOPPING → STOPPED`

An unrecoverable fault transitions to `FAULTED`. A fault does not trigger an automatic device reset, re-enumeration, seize, or daemon termination. Recovery requires a bounded, explicit decision after all resources are known to be quiescent.

### A. Discovery and preflight (read-only)

1. Match only VID `0x0dba`, PID `0x3000`; verify expected revision and full-speed identity.
2. Read current configuration and descriptor data.
3. Verify the descriptor-derived default alt-3 endpoint topology.
4. Determine ordinary ownership/access availability for interfaces 2, 4 and 5.
5. If an interface is owned or unavailable, report the exact reason and stop before any state-changing request.

### B. Startup protocol (not yet approved for hardware execution)

Keep the two known `C0/85` transactions as separate protocol types:

| Source | Request | Response interpretation |
|---|---|---|
| Original Mavericks | `C0/85`, value 1 for `FirmwareHandshake(false)`, index 1, length 1 | Exactly one byte equal to `0x01` causes a 300 ms retry (up to 30 retries after the initial attempt). Any other one-byte response ends the polling loop; it is **not** a proven READY/acceptance signal. The routine returns void. |
| Linux Mbox 2 quirk | `C0/85`, value 1, index 0, length 18 | Separate status structure: byte 0 `0x01` means loading; `0x02` means ready. Linux polls with its own bounded policy. |

Do not merge these requests or borrow Linux's byte meanings for the Mavericks transaction. The similarly named `DigiHandshake::Do` routine is not a second hardware handshake: it is an arithmetic-only calculation reached through the `LatencyProfiler` property handler. Static analysis shows no USB request or device operation in it. Exclude it from the engine startup sequence.

The original legacy startup order also includes configuration and interface-rematch work. Modern macOS already has configuration 1 active, and the old kernel rematch operation is not directly reproducible as a user-space open. Reconcile every phase against the saved modern state before implementing any request. No startup request is automatically issued merely because the device appears.

The legacy Mbox2CS StartupItem also has a separate Boot-service branch: it sends `MessageId = 3` to the companion Boot kext, which dispatches USB-device re-enumeration. Static analysis does not establish firmware upload or LED control in that path; do not replay it on modern macOS. Its normal branch connects to `RayUserClientDevice` and loads preferences, but the remaining user-client method call graph is still a separate static-research task, not a proven audio-start requirement.

### C. Audio-engine configuration

After a separately approved and proven device-startup result, follow the original standard-device default path:

1. Build descriptor-backed service records for the original stream-interface set 2, 3, 4 and 5. Acquire ordinary sessions only through the validated access policy; no seize fallback. The active default data paths are 2, 4 and 5. Interface 3 is disabled and must remain at alt 0; whether it needs an open session to establish that state is unresolved.
2. Prepare all transfer resources before changing alternate settings.
3. Reproduce the original order: request alt 0 for the four stream interfaces, then apply Internal-clock alt 3 to enabled interfaces 2, 4 and 5; keep interface 3 at alt 0. Confirm this against the final field-by-field `kAltInfo` review before implementation.
4. Configure the validated endpoint sample rates (48 kHz first) on data endpoints `0x03`, `0x85` and `0x86`; check every transfer result and actual length, and use endpoint `GET_CUR` readback where supported.
5. Configure the original two-output/four-input stream formats and fixed buffer geometry.
6. Complete all configuration and control setup before reporting the engine ready.
7. Register/activate the HAL device only after the engine can provide a coherent status snapshot.

The Linux/MboxDIY alt-2 setup is a separate reference profile, not the default internal-clock recipe. The AC3/interface-3 alt-6 path is unresolved and excluded.

### D. Start streaming

Engine registration/configuration and actual USB audio start are separate milestones. On CoreAudio StartIO:

1. Accept a start request on the non-real-time lifecycle path.
2. Confirm the current engine generation and all transfer resources.
3. Establish a common full-speed bus-frame start point for playback and both capture pairs.
4. Start the required isochronous requests with a bounded scheduling horizon.
5. Enter RUNNING only after the required transfer paths have reached their defined healthy state.

Do not use a host wall-clock sleep as a substitute for a USB bus-frame timeline.

### E. Stop, reconfigure and unplug

1. Stop accepting new playback submissions.
2. Stop re-arming capture submissions.
3. Cancel/abort outstanding transfers as supported by the chosen API.
4. Drain or account for every in-flight completion with a bounded deadline.
5. Quiesce the shared transport and advance/invalidate its generation.
6. Return alternate settings to zero only where required and only while ordinary ownership is still valid.
7. Close interface/device sessions and release every callback/buffer/event-source resource.
8. Publish STOPPED or FAULTED with a precise reason.

A sample-rate change is a coordinated stop/change/restart transaction. The HAL must use the host's RequestDeviceConfigurationChange / PerformDeviceConfigurationChange lifecycle, not mutate stream formats directly from a property setter or I/O callback.

## 7. Full-speed transfer and timing design

Mbox 2 is USB full-speed. Use 1 ms bus frames; do not port Matt's Eleven Rack high-speed 125 µs microframe scheduler.

Build on the existing rational PCM cadence helper, but feed it only verified Mbox parameters:

- Service interval and endpoint synchronization type from the captured descriptor.
- Sample rate and packed sample width from confirmed device mode.
- Channel count for each endpoint.
- Descriptor maximum packet capacity.
- Feedback endpoint format and semantics for asynchronous playback.

At 48 kHz, a 1 ms interval represents 48 sample frames per channel. For stereo packed 24-bit PCM this is 288 audio bytes per interval; this is arithmetic, not proof that every alt-3 endpoint submits exactly that payload in every transfer. Validate packet cadence, feedback interpretation and any frame variation against the original driver and endpoint descriptors before coding the scheduler.

Use bounded in-flight request pools. Every request has explicit states (free, submitted, completing, reusable/retired), generation, frame range and per-frame status/actual byte counts. Completion handlers must not allocate, block on a mutex, log synchronously, or access UI objects. A failed completion must not silently lose the request or leave the pool permanently depleted.

## 8. CoreAudio ring and multi-client requirements

Capture can use a bounded SPSC producer/consumer ring if one USB engine producer and one HAL consumer are maintained. Publish only complete, correctly aligned four-channel frames.

Playback must preserve absolute sample-time addressing. Matt's Eleven Rack analysis demonstrates why FIFO-only playback is fragile when multiple clients contribute at different sample times. The existing Mbox playback-ring tests establish a single-writer/single-reader model and interleaved sample-time cases, but do not prove concurrent multi-writer safety.

Before wiring the HAL:

- Verify the target AudioServerPlugIn WriteMix callback scheduling/serialization contract.
- If the host guarantees one serialized writer, document that guarantee and test interleaved client timestamps.
- If not, design a bounded multi-writer-safe publication strategy; do not add a blocking mutex to the real-time callback.
- Test overlapping/repeated sample-time writes, gaps, stale frames, ring wrap, restart generation and underrun behaviour.
- Keep hardware clock estimation separate from ring occupancy and client scheduling.

The HAL's GetZeroTimeStamp and DoIOOperation must describe one coherent device timeline. Ring fill level is not the hardware clock.

## 9. Control application integration

The existing app should gain an engine-client layer rather than becoming the USB engine.

Suggested responsibilities:

| Existing app area | Future role |
|---|---|
| `Mbox2Device` model | UI-facing snapshot of detected device, engine state, format and capabilities |
| `Mbox2USBService` | Retire direct production USB ownership; retain only explicitly labelled diagnostics until migrated |
| `ContentView` | Keep the current hardware/configuration/diagnostics presentation; bind controls to acknowledged engine requests |
| Objective-C USB bridge | Keep only if needed for the selected USB API; isolate it inside the engine target rather than the UI target |
| New engine client/supervisor | Start/stop process, exchange control/status messages, monitor exit and generation |
| New protocol/transport library | Shared C/C++ ABI, typed messages, static layout checks and host-independent tests |

The UI should display **Detected**, **Access available**, **Initialised**, **Engine ready**, and **Streaming** as distinct states. Do not collapse them into a single “Connected” indicator. A sample-rate/clock setting is not active until the engine acknowledges the completed configuration transaction. S/PDIF lock and front-panel LED status must be shown only when reliably measured; never infer them from a selected preference or an engine state.

## 10. Proposed source layout

Add new targets/directories on a dedicated implementation branch; do not overwrite the existing app or research:

- `Mbox2Control/` — existing SwiftUI control application.
- `Mbox2Engine/` — new user-space engine executable and process lifecycle.
- `Mbox2Engine/USB/` — USB discovery, ordinary session ownership, descriptor validation and transfer adapter.
- `Mbox2Engine/Protocol/` — typed Mbox startup/configuration requests and response classifiers.
- `Mbox2Engine/Audio/` — full-speed cadence, isochronous request pools, sample packing and clock timeline.
- `Mbox2HAL/` — AudioServerPlugIn object/property/stream implementation only.
- `Shared/Mbox2Transport/` — versioned C-compatible control/status and audio ABI.
- `Tests/Protocol/`, `Tests/Transport/`, `Tests/Engine/`, `Tests/HALContract/` — host-independent deterministic tests and mock-transport tests.

This is a proposed layout, not a claim that these targets already exist.

## 11. Implementation sequence and exit gates

### Stage 0 — design and evidence reconciliation (current)

- Freeze the corrected default topology in tests/docs.
- Resolve original-driver `kAltInfo` fields and the endpoint/transfer factory call sites needed for alt 3.
- Keep the `LatencyProfiler` / `DigiHandshake::Do` calculation out of device startup; static analysis has established that it performs arithmetic only and no USB I/O.
- Reconcile the original one-byte handshake's unusual retry semantics with modern boot-state evidence.
- Keep the 18-byte Linux status transaction separate.
- Resolve the ordinary interface-ownership feasibility gate.
- Review Matt's current ring/engine source and preserve MIT provenance.

**Exit:** no unresolved contradiction in the first internal-clock audio profile, and a supported ordinary access path is identified. No hardware requests are needed for this stage.

### Stage 1 — host-independent engine core

- Implement typed startup/response classification and state transitions.
- Implement descriptor-derived endpoint/profile validation.
- Implement rational full-speed cadence and packet-capacity checks.
- Implement request-pool ownership and bounded stop/drain state machines against a mock USB transport.
- Implement the versioned transport ABI only after the process-sharing and memory-model review.
- Test all error, timeout, unplug, stale-generation and ownership-conflict paths.

**Exit:** deterministic tests pass without physical hardware.

### Stage 2 — engine process and safe discovery

- Create the standalone engine target.
- Integrate ordinary device/interface discovery and read-only preflight.
- Report ownership conflicts without retries that disrupt the system.
- Validate engine supervision and clean process shutdown.

**Exit:** the app can report accurate discovery/access states; no audio transfers yet.

### Stage 3 — device initialisation and native USB audio

Only after the user approves a specific hardware test plan and the ownership gate is resolved:

- Implement the reviewed startup/configuration phases.
- Verify each USB request's return status and actual byte count.
- Verify selected alternate settings and endpoint sample rates.
- Start playback, then capture pair A, then capture pair B under separate bounded tests.
- Align both capture pairs and validate four-channel capture.
- Validate feedback and long-duration clock stability.

**Exit:** real, repeatable packed-24-bit audio transfers with correct channel/sample timing.

### Stage 4 — CoreAudio integration

- Implement the HAL device/streams and lifecycle callbacks.
- Validate the process boundary and shared-memory mapping on the target macOS release.
- Integrate bounded StartIO/StopIO control and nonblocking DoIOOperation.
- Test multi-client playback and four-channel capture, timestamp continuity and restart behaviour.

**Exit:** Audio MIDI Setup reports valid formats/channels and real CoreAudio playback/capture works.

### Stage 5 — control app and product integration

- Replace preview-only controls with engine-backed, acknowledged operations.
- Add accurate device/engine/stream status and diagnostics.
- Package the engine and HAL plug-in with a reversible installer/uninstaller.
- Validate clean install, update, unplug/replug, app exit, engine crash and macOS restart.

**Exit:** one coherent Mbox 2 product, controlled through the existing app.

### Stage 6 — DAW validation

After CoreAudio works independently, validate recording/playback in Universal Audio LUNA. Then test 44.1 kHz, S/PDIF clocking, input-source routing and any additional supported controls.

## 12. Open questions that must remain visible

1. Can modern macOS provide supported ordinary ownership of interfaces 2, 4 and 5 without evicting `usbaudiod`?
2. What are all 12 original `kAltInfo` records' fields and the exact default alt-3 stream implementation classes?
3. What exact packet cadence, feedback format and byte order apply to the alt-3 48 kHz path?
4. How do interfaces 4 and 5 map to analogue and S/PDIF channels, and are all four channels simultaneous in the standard default mode?
5. What is the modern-safe interpretation of the original void-returning one-byte handshake, and what role does the separate boot kext/re-enumeration path play?
6. What additional hardware-control or firmware-version operations are invoked through the normal Mbox2CS `RayUserClientDevice` path, and are they required for audio or only optional configuration UI?
7. Which shared-memory mapping mechanism and Mach-service launch model are supported by the target AudioServerPlugIn sandbox?
8. Is CoreAudio WriteMix serialized on the target host, or is a multi-writer-safe playback ring required?
9. Which hardware controls (gain, phantom power, DI, pad, clock, S/PDIF source/lock) are genuinely host-controlled, and what original protocol evidence supports each?
10. Does 44.1 kHz work in the modern engine, or should the first release deliberately expose only the proven 48 kHz mode?

## 13. Safety, licensing and evidence policy

- Keep SIP and normal Startup Security enabled.
- No kernel extension, DriverKit fallback, root USB takeover, seize, daemon termination or forced interface capture.
- No speculative firmware upload, DFU, EEPROM write or reset/re-enumeration.
- Hardware operations require a separate explicit approval and a clear warning explaining the exact request/side effect.
- Every implementation claim must distinguish source inspection, host-independent test, build result, USB enumeration, device initialisation, actual audio transfer and CoreAudio audio.
- Preserve Matt Housley's MIT notice and Simon Clayden's MboxDIY MIT notice wherever their code is copied/adapted. Keep the Mbox project's own licence and third-party notices accurate.
- This document is a proposal. It does not assert that the engine, HAL, shared-memory bridge, four-channel audio, or modern ownership path has been implemented or proven.

## Source documents in this repository

- `research/standard-mbox2-default-altsetting-and-interface-selection-2026-12-15.md`
- `research/engine-start-to-isochronous-transfer-chain-2026-12-15.md`
- `research/mbox2-current-source-engine-readiness-audit-2026-12-15.md`
- `research/mbox2-engine-hal-lifecycle-control-contract-2026-12-15.md`
- `research/mbox2-audioserverplugin-process-boundary-and-deployment-2026-12-15.md`
- `research/mbox2-audioserverplugin-writemix-concurrency-contract-2026-12-16.md`
- `research/mbox2-full-speed-pcm-cadence-arithmetic-2026-12-15.md`
- `research/matt-to-mbox2-integration-map-2026-12-15.md`
- `research/mboxdiy-complete-source-audit-2026-12-18.md`
- `research/mavericks-handshake-response-classification-2026-12-15.md`
- `research/modern-macos-boot-reconstruction-gap-analysis-2026-12-16.md`
- `protocol/include/mbox2/engine_boot_sequence.hpp`
- `protocol/include/mbox2/transport_abi.h`
- Apple TN3190: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations
- Matt Housley: https://github.com/Matt-Housley/eleven-rack-driver
- MboxDIY upstream: https://github.com/simonwjc/mbox2-macos-driver
