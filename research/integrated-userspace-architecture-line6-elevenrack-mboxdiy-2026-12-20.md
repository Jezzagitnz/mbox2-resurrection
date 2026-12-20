# Integrated Mbox 2 user-space architecture — Line 6, Eleven Rack and MboxDIY synthesis

Date: 2026-12-20
Status: design consolidation; no hardware actions performed
Branch: `design/mbox2-integrated-replacement`

## Purpose

Consolidate the Mbox 2 reverse-engineering results with three open-source implementation references:

1. **Line 6 CoreAudio** — separate USB daemon, shared-memory transport and AudioServerPlugIn packaging/lifecycle.
2. **Matt Housley's Eleven Rack Driver** — macOS user-space USB isochronous engine and, especially, CoreAudio sample-time-addressed playback-ring handling.
3. **MboxDIY** — the closest device-specific modern macOS implementation; useful for Mbox boot-request, endpoint, format and bus-frame-clock observations, but its ownership workaround is explicitly incompatible with this project.

The resulting design remains one modern macOS user-space implementation. It does not introduce a kernel extension or DriverKit fallback, and it does not use root-only USB access, device/interface seize, DeviceCapture, process termination or forced takeover.

## Executive architecture

The strongest synthesis is:

`ordinary IOUSBHost daemon → two-way shared-memory audio transport → AudioServerPlugIn → CoreAudio clients`

The daemon and plug-in are separate processes/components:
- A per-user LaunchAgent runs the USB daemon independently.
- The daemon alone owns ordinary USB sessions, protocol state, endpoint pipes and isochronous scheduling.
- The AudioServerPlugIn publishes the CoreAudio device and transfers audio to/from shared memory. It performs no USB requests.
- A small configuration/status utility may observe and request supported settings, but must not become a second USB owner.

**The transport implementation is not Line 6's libusb layer.** It is Apple's IOUSBHost app framework with options NONE and an explicit no-match configuration handoff, subject to hardware validation. The Line 6 project contributes process boundaries, watchdog/reconnect patterns, shared-memory packaging and HAL self-test discipline.

## What each reference contributes

### Line 6 CoreAudio

Transfer:
- separate per-user USB daemon and HAL plug-in;
- POSIX shared-memory ABI with explicit versioning and atomic sequence counters;
- asynchronous isochronous transfer lifecycle and multiple requests in flight;
- watchdog and device-presence handling;
- HAL property consistency checks and isolated test harness;
- ad-hoc signing and local installation pattern.

Do not transfer:
- libusb macOS open path, because it calls `USBDeviceOpenSeize`;
- POD X3 endpoint numbers, sample geometry, clock assumptions or output-silence requirement;
- its input-only HAL model or host-clock-only drift strategy.

Source: https://github.com/pbannykh/line6-coreaudio

### Eleven Rack Driver

Transfer:
- real macOS user-space isochronous transfer experience;
- time-addressed playback ring keyed to CoreAudio output sample time, not a simple append-only FIFO;
- separation between USB engine and AudioServerPlugIn;
- practical Apple Silicon and macOS deployment lessons.

Do not transfer:
- its `USBDeviceOpenSeize` fallback;
- Eleven Rack endpoint IDs, descriptors, packet sizes, feedback arithmetic or device-specific clock assumptions.

The playback ring lesson is particularly important. AudioServerPlugIn may issue WriteMix work for multiple clients and sample-time windows; the engine must consume the correct time-addressed output region rather than assume callback arrival order is the audio timeline.

Source: https://github.com/Matt-Housley/eleven-rack-driver

### MboxDIY

Repository: https://github.com/simonwjc/mbox2-macos-driver

Direct source review clarifies several details:

- It is an Mbox-specific AudioServerPlugIn and USB engine.
- Its current README documents 2 inputs / 2 outputs, 24-bit, 48 kHz. The source contains both capture and playback paths, despite an older top-of-file comment that calls it input-only.
- It opens interface 4 alternate setting 2 for two-channel capture on endpoint 0x85 and interface 2 alternate setting 2 for two-channel playback on endpoint 0x03.
- It sends three-byte 48 kHz endpoint sample-rate requests to endpoints 0x85, 0x86 and 0x03.
- It uses 48 samples per 1 ms USB frame and packed signed 24-bit big-endian stereo samples.
- It uses the USB bus frame counter to map USB time onto the HAL sample-time line.
- Its playback ring is indexed by CoreAudio output sample time, an important independent confirmation of the Eleven Rack ring design.
- It uses multiple asynchronous isochronous transfers and has a realtime USB thread.

**Critical exclusion:** its macOS 14+ helper deliberately sends SIGTERM to `usbaudiod` so the driver can take interfaces. Its USB engine also uses ordinary `USBDeviceOpen`, then proceeds to `SetConfiguration(1)` and races/waits for interfaces to become available. This project must not use the helper, stop `usbaudiod`, or imitate that takeover race.

**Protocol distinction:** MboxDIY uses the Linux-style boot-status request `0xC0 / 0x85 / wValue=1 / wIndex=0 / wLength=18`, expecting response byte `0x02`. The original Mavericks driver uses a distinct request shape with `wIndex=1`, `wLength=1`, and response byte `0x01` as the retry/loading state. These are not interchangeable. The protocol core must retain separate named request variants until the original five-stage handshake helpers and device state prove which sequence is correct for the target firmware.

MboxDIY does not demonstrate the four-input target: it streams the two-channel endpoint 0x85 only. It does not implement the second capture endpoint 0x86 or the original driver's full feedback/external-clock machinery. Its alt-2 choices also must not silently replace the original driver's default internal-clock alt-3 topology.

Source: https://github.com/simonwjc/mbox2-macos-driver

## Proposed components

### A. USB daemon — ordinary access only

A standalone, non-root, per-user process using Apple's IOUSBHost app framework.

Responsibilities:
- locate VID 0x0dba / PID 0x3000 / bcdDevice 0x0138;
- create parent IOUSBHostDevice with `IOUSBHostObjectInitOptionsNone`;
- retain the parent session while controlling the device;
- perform the configuration handoff only in an explicitly approved hardware phase;
- enumerate direct child IOUSBHostInterface services after configuration;
- create child interface clients with options NONE;
- manage protocol state, endpoint pipes, transfers, clock estimation and recovery;
- publish capture/playback frames through shared memory.

Ownership gate:
1. First run the existing read-only parent-access probe while `usbaudiod` is in its normal state.
2. If ordinary parent access is denied, stop. Do not try DeviceCapture, DeviceSeize, seize APIs, privileged helpers, process termination or SIP changes.
3. Only after explicit user approval, test `configureWithValue(1, matchInterfaces:false)`. This sends USB SET_CONFIGURATION and terminates existing configured child-interface services; it is state-changing.
4. First inspect the resulting child registry entries without opening them.
5. A subsequent ordinary open of one replacement interface is a separate approval and test.
6. If any ordinary access stage fails, preserve the exact error and stop. No forced fallback.

Apple documents that `matchInterfaces:false` skips matching and that the configuration change terminates previously configured child interfaces. This supports the design but does not prove the Mbox hardware/driver handoff will work.

Apple references:
- https://developer.apple.com/documentation/iousbhost/iousbhostdevice/configurewithvalue:matchinterfaces:error:
- https://developer.apple.com/documentation/usbdriverkit/iousbhostdevice/setconfiguration
- https://developer.apple.com/documentation/iousbhost/iousbhostpipe

### B. Transport-independent protocol core

Keep protocol semantics independent of IOUSBHost so tests can use a fake transport and so no unverified request is emitted accidentally.

Represent each request as a named, separately tested operation with:
- recipient/type/direction;
- request code, value, index and length;
- expected response length and response-state mapping;
- retry interval/count and timeout;
- preconditions and postconditions;
- explicit classification: read-only, device-state-changing, or streaming.

Do not combine the Mavericks and Linux/MboxDIY boot requests. Continue static analysis of the original `DigiHandshake::Do` stages and the original startup call graph. Device initialisation remains a gated state machine; a status byte is not enough to claim that the hardware is ready for audio.

### C. Mbox stream topology

Use the standard Mbox 2 internal-clock PCM topology as the initial full-featured target, based on the original driver and descriptor analysis:

| Function | Interface | Endpoint | Target |
|---|---:|---:|---|
| Playback | 2 | 0x03 OUT | 2 channels |
| Playback feedback | 2 | 0x83 IN | decode from original driver / descriptors |
| Analog capture | 4 | 0x85 IN | 2 channels |
| S/PDIF capture | 5 | 0x86 IN | 2 channels |

Target four capture and two playback channels, 48 kHz and packed signed 24-bit big-endian USB samples. The second capture endpoint is mandatory for the four-input requirement. MIDI and S/PDIF output can remain later milestones, but S/PDIF capture cannot be dropped.

Use the original driver's selected alternate settings and clock-source rules as the authority. Its standard internal-clock/default path is alt 3; MboxDIY's alt 2 is a distinct implementation choice and must not be copied without reconciling descriptor and clock-source state.

### D. Isochronous transfer engine

Use Apple's asynchronous IOUSBHostPipe isochronous frame-list API (or transaction-list API if the Mbox frame model maps more cleanly) with bounded, preallocated transfer buffers and multiple requests in flight.

Adapt the general lifecycle ideas from Line 6 and MboxDIY:
- queue transfers ahead of the controller's current frame;
- process each frame's completion status and actual byte count independently;
- distinguish underrun, missed frames, endpoint errors, disconnect and cancellation;
- keep callbacks short and requeue only while the engine is in a valid running state;
- drain/cancel all transfers before changing alternate settings or releasing interfaces;
- monitor forward progress with a watchdog and reconnect only after a clean teardown.

Use the original Mbox driver's USB-controller frame scheduling as the baseline: its stream start coordinates around controller frame +2 and four-frame alignment for the asynchronous path. Exact modern API scheduling, frame-list sizes, endpoint packet capacities and lead time must be derived from Mbox descriptors and tested; do not copy Line 6's eight-packet batching or MboxDIY's fixed transfer counts as universal values.

The feedback endpoint 0x83 is a first-class part of the playback design. Decode its units, fixed-point representation, update cadence and stability handling from the original driver's `AsyncFeedback` / `ProcessFeedbackData` / `CheckForSampleRateChange` code before finalising playback packet sizing. MboxDIY's playback implementation is useful as a baseline but does not implement this feedback path.

### E. Shared-memory audio ABI

Use a versioned shared-memory segment with explicit device generation, sample rate, channel layout, format and clock metadata.

Two independent time-aware rings:
1. **Capture:** daemon writes timestamped four-channel frames; HAL reads the requested input sample-time window.
2. **Playback:** HAL writes CoreAudio output at the supplied output sample time; daemon reads the matching sample-time window for upcoming USB frames.

Use monotonically increasing absolute sample positions and atomic publication of completed blocks. The playback ring must be time-addressed, not a FIFO. Define bounded behaviour for:
- missing capture data → silence plus a discontinuity counter;
- playback underrun → transmit silence, never replay stale audio;
- producer overrun → advance/drop according to a documented policy and increment a counter;
- USB frame discontinuity → mark a new generation/re-anchor the time mapping.

Do not put blocking locks, USB calls, memory allocation or logging on the HAL real-time IO path.

### F. Clock and timeline model

Use the Mbox USB bus/controller frame counter as the hardware-time anchor, as demonstrated by the original driver and MboxDIY. Use the original feedback/external-clock path to estimate device rate and schedule output. Maintain a monotonic HAL zero-timestamp timeline with controlled rate tracking.

Do not copy:
- Line 6's host-clock-only fixed 48 kHz timeline;
- MboxDIY's clock estimator as a substitute for decoding the original feedback endpoint;
- Eleven Rack's clock assumptions or endpoint calculations.

The HAL zero timestamp must be stable within a period and monotonic between periods. Device-rate correction must be slow, bounded and tested for both internal and external clock modes. External S/PDIF clock mode can follow after internal-clock duplex is stable.

### G. AudioServerPlugIn

Keep the HAL component small and deterministic:
- publish one device with 4 input channels and 2 output channels;
- expose a 48 kHz initial mode and only formats actually supported by the device;
- implement ReadInput and WriteMix against time-addressed shared memory;
- maintain consistent HasProperty/GetPropertyDataSize/GetPropertyData answers;
- answer only valid object/scope/element combinations;
- remove/re-add or mark the device unavailable cleanly when daemon/device state changes;
- never access USB directly.

Run the USB daemon as an independent per-user LaunchAgent. Do not spawn it from the sandboxed HAL host or assume a child process escapes its parent's sandbox.

### H. Test strategy

Before hardware:
- protocol request/response unit tests for both distinct handshake candidates;
- descriptor-driven endpoint and packet-geometry tests;
- S24_3BE conversion tests including negative full-scale and boundary values;
- capture packet-boundary/channel-alignment tests;
- playback sample-time window and multi-client WriteMix overlap tests;
- feedback decoder fixed-point and jitter tests using captured/reference vectors;
- ring overrun/underrun and disconnect-generation tests;
- HAL property-sweep harness and simulated known-tone input/output tests.

After hardware approval, test in strict layers:
1. ordinary parent access;
2. configuration no-match handoff;
3. direct child enumeration;
4. ordinary single-interface open;
5. approved device initialisation protocol;
6. alternate-setting and endpoint discovery;
7. one capture endpoint at a time;
8. playback with verified feedback scheduling;
9. add second capture endpoint;
10. CoreAudio full-duplex recording/playback;
11. LUNA only after CoreAudio is stable.

Each hardware stage requires a separate warning and approval. The initial parent probe is read-only; SET_CONFIGURATION, vendor requests, alternate-setting changes, interface opens and streaming are not read-only.

## Implementation order

1. **Ownership first:** finish the no-seize parent/options-NONE and no-match handoff investigation. No audio-engine code can bypass a denied interface open.
2. **Protocol truth:** finish original handshake-stage disassembly; keep alternate boot request shapes separate.
3. **Transport core:** implement IOUSBHost session, direct-child interface discovery, explicit lifecycle and asynchronous frame-list transfer abstraction, behind strict feature gates.
4. **Audio engine:** implement descriptor-derived capture/playback streams, feedback decoder and USB-frame/sample-time mapping.
5. **Shared-memory ABI:** implement independent capture and time-addressed playback rings.
6. **HAL:** implement four-in/two-out properties and callbacks, plus isolated self-test.
7. **Validation:** staged hardware proof, then LUNA.

## Explicit non-goals

- No `USBDeviceOpenSeize`, `USBInterfaceOpenSeize`, `IOUSBHostObjectInitOptionsDeviceSeize`, `DeviceCapture`, or equivalent.
- No killing/restarting `usbaudiod`, launchd manipulation to make it release interfaces, or takeover races.
- No root/privileged USB daemon.
- No kernel extension or DriverKit fallback.
- No reduced SIP or Startup Security.
- No firmware modification as the primary route. Custom firmware remains a separate, secondary research track.

## Design verdict

**Still viable, with ownership handoff as the hard gate.**

The references now cover complementary parts of the design:
- Line 6 proves the daemon/shared-memory/HAL process split is practical.
- Eleven Rack supplies the CoreAudio time-addressed playback-ring lesson and macOS USB isochronous implementation experience.
- MboxDIY supplies the closest Mbox-specific 24-bit BE, 48 kHz, endpoint 0x85/0x03, bus-frame timing and sample-rate request example.

None solves the Mbox ownership conflict. MboxDIY's helper explicitly violates our no-kill/no-takeover rule, and its driver does not expose the second capture endpoint or the original feedback-clock logic. The ordinary IOUSBHost options-NONE + matchInterfaces:false path remains the only active ownership experiment. If that path is denied by macOS, stop and report it; do not escalate.

No hardware operations were performed while preparing this design.
