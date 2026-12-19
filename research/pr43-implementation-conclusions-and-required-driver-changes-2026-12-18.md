# PR #43 implementation conclusions and required driver changes

**Date:** 18 December 2026  
**Branch:** `design/mbox2-integrated-replacement`  
**Status:** implementation review and ordered change plan; no hardware I/O authorised.

## Executive conclusion

PR #43 is a useful architecture and evidence consolidation, but it is not yet a driver. It defines the right broad separation (existing control app, USB engine, CoreAudio plug-in) and records the correct original-driver default topology. The next work must convert that design into a tested, Mbox-specific engine. Do not spend the next iteration adding more general architecture prose.

The strongest concrete findings are:

1. MboxDIY v1.1 proves that an AudioServerPlugIn can publish a stable two-stream CoreAudio device independently of whether its USB engine works. Its actual USB transport is only stereo capture on interface 4 alt 2 / endpoint 0x85 and stereo playback on interface 2 alt 2 / endpoint 0x03. It does not activate interface 5, despite sending a rate request to endpoint 0x86.
2. The original Digidesign default Internal-clock path is different: playback interface 2 alt 3 / endpoint 0x03, explicit feedback endpoint 0x83, and capture interfaces 4 and 5 alt 3 / endpoints 0x85 and 0x86. This is the first complete 2-out/4-in target.
3. Interface 3 is not a second simultaneously active playback path in the default profile. It remains alt 0 when AC3 is disabled. Treating interface 2 and 3 as equivalent active playback interfaces is an implementation bug.
4. The present project already contains useful protocol, cadence, ring and lifecycle tests, but those are host-independent scaffolding. There is no complete USB engine or installed HAL implementation in this branch.
5. The largest external gate remains supported access to interfaces 2, 4 and 5 on current macOS. A virtual HAL device can be published without solving that gate. Apple's TN3190 explicitly says an AudioServerPlugIn without a dext needs a codeless dext to inhibit Apple's USB audio class driver when direct custom USB control is required. The project's current no-dext/no-DriverKit constraint therefore remains a real unresolved blocker for the raw USB path, not a reason to pretend stream publication is impossible.

## Corrections and changes required in existing code

### A. Make USB topology and CoreAudio topology separate models

Current file: `Mbox2Control/Models/Mbox2AudioStreamTopology.swift`.

The current assignments group interfaces 2+3 as playback and 4+5 as capture. That is a logical grouping, not an adequate active USB profile. It can mislead implementation because interface 3 is disabled in the default Internal-clock profile.

Replace or extend this model so it explicitly represents:

- Logical HAL playback stream: 2 channels.
- Logical HAL capture stream: 4 channels.
- Physical USB playback endpoint: interface 2, alt 3, endpoint 0x03 OUT.
- Physical playback feedback: interface 2, alt 3, endpoint 0x83 IN; not an audio channel.
- Physical capture pair A: interface 4, alt 3, endpoint 0x85 IN.
- Physical capture pair B: interface 5, alt 3, endpoint 0x86 IN.
- Interface 3: disabled at alt 0 for default Internal clock; reserve its alt-6 descriptor path for separately researched AC3 mode.
- Separate alt-2 S/PDIF-clock profile, not silently mixed with the default alt-3 profile.

The model should expose profile selection and active endpoints as data, not infer active endpoints by grouping interface numbers. Add tests that fail if interface 3 is marked active in the default profile, interface 5 is omitted, endpoint 0x83 is counted as audio, or the profile accidentally selects alt 2.

### B. Strengthen the authoritative C++ profile and tests

Current file: `protocol/include/mbox2/engine_boot_sequence.hpp`.

The file already records the default alt-3 endpoint addresses, packet capacities, default interface mask and channel counts. Promote this into the one authoritative USB profile consumed by engine code and tests. Avoid maintaining duplicate endpoint lists in Swift, C++, and USB service code.

Add deterministic tests for:
- Internal clock + AC3 disabled => active interfaces 2, 4, 5 at alt 3; interface 3 alt 0.
- Active data endpoints exactly 0x03, 0x85, 0x86.
- Feedback endpoint exactly 0x83, 3-byte payload, never included in PCM channel count.
- 2 playback channels and 4 capture channels for standard device type.
- Interface 5 capture is mandatory for full topology.
- Alt 2 is a distinct profile and must not be selected by the default Internal-clock setting.
- Interface 3 alt 6 remains unavailable until its original-driver configuration path is resolved.

The existing `kStreamInterfaces` table contains all four interface records because the original driver models both possible output paths. Keep that historical inventory if useful, but do not treat every record as active simultaneously.

### C. Keep MboxDIY startup as evidence, not as the Mbox startup recipe

MboxDIY's 18-byte `C0/85` status query (index 0) is not the original Mac driver's one-byte `C0/85` request (index 1). Its code continues after READY is absent and ignores some rate-setting results. Do not copy that permissive behaviour.

Keep three concepts separate in typed protocol code:
- Original Mac one-byte polling request and its unusual retry semantics.
- Linux 18-byte READY/loading status structure.
- USB Audio class endpoint SET_CUR/GET_CUR rate requests.

Every implemented request must validate IOReturn, actual transfer length and response semantics. The endpoint-rate transaction targets data endpoints 0x03, 0x85 and 0x86; never the feedback endpoint. GET_CUR/readback should be recorded where the original device supports it.

Do not replay old kernel interface-rematch operations or SetConfiguration(1) automatically on modern macOS. The saved host evidence already shows configuration 1. Establish a modern, non-disruptive sequence rather than copying legacy calls literally.

### D. Build the real transfer engine around the original stream classes

The default profile requires three independent isochronous data paths:
- Playback: interface 2 alt 3, endpoint 0x03 OUT, with feedback from 0x83 IN.
- Capture A: interface 4 alt 3, endpoint 0x85 IN.
- Capture B: interface 5 alt 3, endpoint 0x86 IN.

The original driver identifies playback as `AsyncWrite` and both capture paths as `AdaptiveRead`. These are not interchangeable generic bulk queues. The implementation work still needed is:

1. Resolve every relevant `kAltInfo` field and descriptor attribute for alt 3: endpoint synchronization type, usage, interval, packet geometry and feedback association.
2. Decode the 3-byte full-speed feedback value and its fixed-point units from the original implementation and USB specification. Do not assume one fixed 48-frame packet forever.
3. Implement independent completion accounting and bounded request pools for all three data paths.
4. Implement two capture-pair timelines and only publish a four-channel frame when both pairs for that sample range are accounted for.
5. Implement bounded stop/drain and stale-completion rejection before buffer reuse or generation changes.
6. Validate native packed 24-bit byte order, sign extension and channel order against MboxDIY/Linux and the original Mac conversion path before writing sample conversion code.

At 48 kHz full-speed, 48 stereo sample frames per millisecond produce 288 bytes per stereo data endpoint. This is a capacity/cadence calculation, not proof that every transfer completion always contains exactly that amount. The endpoint's 296-byte max packet is a maximum, not a packet recipe. Apple TN3190 confirms that explicit full-speed feedback payloads are 3 bytes; it does not define the Mbox's feedback value or cadence.

### E. Do not freeze the current float32 transport ABI

Current files:
- `protocol/include/mbox2/transport_abi.h`
- `protocol/include/mbox2/capture_ring.h`
- `protocol/include/mbox2/playback_ring.h`

These are useful tested prototypes, but the current shared frames are float32 even though the hardware transport is packed 24-bit. The design text says float conversion is not required for the first milestone, while the current ABI makes float samples the shared representation. That is a contradiction.

Before freezing ABI v1, choose and document the actual first end-to-end sample representation. To honour the current project requirement, prefer a packed 24-bit integer frame representation through the engine/shared transport/HAL where the AudioServerPlugIn format permits it. If a CoreAudio boundary requires conversion, keep it at that boundary and test it separately; do not force float conversion into the USB engine. Update capture/playback ring types, alignment, tests and static layout assertions together. Do not silently change the current ABI after it is deployed; it is still draft scaffolding, so make the correction before freezing/versioning it.

### F. Move production USB ownership out of the SwiftUI app

Current file: `Mbox2Control/Services/Mbox2USBService.swift`.

This class currently contains device discovery, device/interface opening, handshake probes, and interface 2/4/5 opens. It is useful diagnostic history, but it must not remain a second production USB owner after the engine exists.

Required changes:
- Keep the SwiftUI app as the sole UI/control surface.
- Move production USB discovery, ordinary ownership, control requests and isochronous transfers into one standalone engine process.
- Reduce the app's USB service to explicitly read-only diagnostics or remove it from the production path once the engine reports equivalent status.
- The app must consume acknowledged engine status; selecting a rate/clock in the UI must not imply the device accepted it.
- Do not introduce a helper that kills/restarts `usbaudiod`, a seize fallback, a privileged LaunchDaemon, or automatic USB reset/re-enumeration.

### G. Make HAL publication stable, but never misreport audio health

The HAL should publish the intended logical 2-out/4-in topology independently of USB transport state. Its status must distinguish:
- device/streams published;
- physical device detected;
- required USB ownership available;
- hardware startup/configuration completed;
- all three isochronous paths running;
- capture/playback healthy.

A published stream is not a working stream. If the engine is unavailable, the HAL should remain stable and return documented silence/discontinuity behaviour, while the control app displays the actual fault. Do not set a single generic “connected/alive” flag to imply all these states.

### H. Preserve the useful ring and lifecycle work, with explicit remaining gaps

- Capture SPSC ring: useful host-independent primitive; must be changed to the selected packed-24 representation and tested for paired capture alignment.
- Playback ring: retain absolute sample-time addressing and atomic slot publication. It correctly avoids assuming monotonically increasing callback timestamps. Its one serialized writer precondition remains an integration gate; do not add a blocking lock to DoIOOperation.
- Shared ABI: add validated region offsets, bounds, alignment, generation ownership and process-shared lock-free atomic tests before deployment.
- HAL callbacks: mapping/attach/control work belongs on a non-real-time lifecycle path; DoIOOperation is explicitly nonblocking.
- Engine lifecycle: STARTING must not become RUNNING merely because a start command was queued. It becomes RUNNING only after required transfers are completing and sample time advances.

## Recommended implementation order

### 1. Correct profile model and tests (no hardware)
- Fix the Swift USB-vs-HAL topology distinction.
- Make the C++ default profile authoritative.
- Add exact active endpoint/interface/alternate/feedback tests.
- Resolve alt-3 descriptor attributes and original `kAltInfo` records.

### 2. Correct native PCM and transport (no hardware)
- Settle packed 24-bit signed representation and channel ordering.
- Revise the draft shared ABI and ring types before version freeze.
- Test four-channel capture-pair alignment and time-addressed playback.
- Preserve full-speed 1 ms timing; do not port Eleven Rack high-speed constants.

### 3. Implement the host-independent engine core (no hardware)
- Typed original-Mac handshake result classifier.
- Typed endpoint SET_CUR/GET_CUR request builder/response checker.
- Descriptor/profile validator.
- Full-speed packet cadence and feedback decoder.
- Mockable isochronous request pool with bounded completion/re-arm/drain.
- Deterministic tests for every failure, short transfer, unplug, stale generation and ownership conflict.

### 4. Resolve the supported ownership path (research and platform validation)
- Determine whether current macOS can give the engine ordinary access to interfaces 2, 4 and 5 under the project's security constraints.
- Do not infer access from interface 6 or from a published CoreAudio device.
- If direct access still requires inhibiting Apple's class driver through a codeless dext, report the constraint conflict plainly. Do not bypass it.
- Keep the CoreAudio-client fallback only if Apple actually publishes usable channels; the saved inventory currently says it does not.

### 5. Implement and integrate the engine, then HAL
- Add the standalone engine target and move USB ownership into it.
- Implement each USB stream separately, beginning with one isolated path, then both capture pairs, then feedback-controlled playback.
- Add HAL publication and transport attachment only after the shared ABI and engine lifecycle are stable.
- Integrate the existing control app last, using acknowledged engine state.
- Test real CoreAudio audio before attempting LUNA.

## What this means for the current PR

PR #43 should remain a draft until the corrected profile tests, transport representation decision, and supported ownership answer are documented. The next code-bearing branch should implement the profile model and host-independent engine core; it should not start by adding another app, rewriting the UI, or making unapproved hardware requests.

No hardware operations, USB requests, interface opens, service termination, reset, reconfiguration or firmware actions were performed for this review.


## 11. Health must be proven by completed transport, not HAL publication

The branch now contains `protocol/include/mbox2/engine_health.hpp` and `protocol/tests/engine_health_tests.cpp`.

The health contract keeps `streamsPublished` as a separate fact. It does not report healthy audio until:
- the device is detected and ordinarily opened;
- the original handshake poll exits on a non-retry response (response `1` remains a retry marker, and a retry-limit exit is not ready);
- interfaces 2, 4 and 5 are ordinarily open;
- the default alt-3 profile is configured;
- valid 3-byte feedback has been received;
- playback completions have succeeded;
- both capture interface pairs have advanced;
- hardware sample time has been observed at two distinct increasing values.

Exclusive device/interface access is a hard fault. There is no seize fallback. Transfer errors, capture overrun and sample-time regression are explicit health failures. The model is updated on a serialized engine/control thread; the HAL real-time callback must not call it directly.

The C++ health test compiled with `-Wall -Wextra -Werror` and passed. It verifies that publishing streams alone is insufficient and that a single sample-time observation is not evidence of progression.


## 12. Playback now has a packed-24 packet-composition path

The branch now contains:
- `protocol/include/mbox2/packed_s24_frames.h`: common six-byte stereo and twelve-byte four-channel packed frame definitions;
- `protocol/include/mbox2/packed_s24_playback_ring.h`: absolute-sample-time S24_3BE playback ring with slot sequence tags, stale-write rejection and silence for missing sample times;
- `protocol/include/mbox2/async_write_batch.h`: composes the original four-frame AsyncWrite batch directly from the latest feedback value and packed playback ring;
- `protocol/tests/packed_s24_playback_ring_tests.c` and `protocol/tests/async_write_batch_tests.c`: tests for absolute-time wrap, stale samples, missing-sample silence, 48 kHz, 44.1 kHz, 48.5 frames/ms clock drift, 49-frame/294-byte USB packets, generation errors and transactional sample-time/accumulator rollback.

The composer returns four independent packet buffers, each with its own sample-frame count and exact byte request. It does not convert to float32. Its fractional accumulator and next sample time are committed only after the whole four-packet batch has been planned and filled.

The feedback sanity range is deliberately not the exact descriptor nominal range: it allows a small clock deviation around 8–48 kHz, while the original AsyncWrite packet guard is the 294-byte sample-aligned payload (296-byte descriptor maximum rounded down to a multiple of six). A 49-frame stereo S24 packet is 294 bytes and is therefore valid; rejecting all feedback values above exactly 48.000 frames/ms would be too strict for an asynchronous clock.

The C11 feedback and integrated AsyncWrite tests compiled with `-Wall -Wextra -Werror` and passed. This completes the host-independent packed-24 playback packet composer. It is not yet wired to `IOUSBInterfaceInterface500::WriteIsochPipeAsync()`, and the original 248-count feedback-rate-change callback remains to be decoded and implemented.


## 13. Dynamic feedback stability model added

The branch now contains `protocol/include/mbox2/feedback_stability.h` and `protocol/tests/feedback_stability_tests.c`.

The model derives the original stability window from `0x100 / bRefresh`; the captured endpoint has `bRefresh=2`, so the window is 128 feedback callback observations. It models separate candidate-rate and candidate-mode countdowns, and the original mode mapping for success versus `kIOReturnNoBandwidth` with or without non-zero feedback. It also includes the original `FeedbackIsValidSampleRate` arithmetic as a helper that takes the packet-size limit explicitly.

The C11 stability/bandwidth test compiled with `-Wall -Wextra -Werror` and passed. This is not yet connected to the actual service callback or the sample-rate-change worker action.

The external-sample-rate fallback composer has now been added to `async_write_batch.h`. It follows the original fields-4/8 rate representation and the two accumulators at offsets `0x228/0x22c`, composing four packed-S24 USB-frame packets transactionally. Tests cover 44.1 kHz's every-tenth-frame extra sample, a carried Q16 fraction, 48 kHz batch composition and over-bandwidth rejection. These tests also pass standalone with `-Wall -Wextra -Werror`.


## 14. Original AsyncWrite request pool reproduced

The original `AsyncWrite::FinalizeBuffers` allocates 100 request buffers, 100 completion records and a 400-entry isochronous frame list. `UsbFrameListInit` builds four frame requests per batch, and `CheckForCompletedFrames` advances the 400-entry ring and submits at four-frame boundaries. The 296-byte endpoint maximum is rounded down to 294 bytes because each packed stereo S24 sample frame is six bytes; each request therefore carries 4 × 294 = 1176 payload bytes.

The branch now records this geometry in `engine_boot_sequence.hpp` and implements `protocol/include/mbox2/async_write_request_pool.h`: 100 fixed slots, each holding one four-frame batch, with explicit FREE/COMPOSING/READY/SUBMITTED/COMPLETED/FAILED states, request IDs and stream generations, stale-completion rejection, short-frame detection and non-blocking pool exhaustion. The C11 request-pool test compiled with `-Wall -Wextra -Werror` and passed.

This follows the original Mbox 2 request geometry rather than copying Matt's Eleven Rack high-speed request count or frames-per-request. The pool remains host-independent and is not yet connected to macOS USB submission/completion callbacks.


## 15. AdaptiveRead packed capture ingestion added

`packed_s24_capture_pair.h` now includes `Mbox2PackedCaptureRingPushIsochPacket()`. The helper accepts raw completed packet bytes plus the expected sample-frame count, copies packed S24_3BE data without conversion, zero-fills any short-transfer tail, records per-interface underruns and commits the entire expected packet atomically. A ring-full condition rejects the whole packet rather than inserting a partial range.

The existing paired reader still gates on the minimum ready count across interfaces 4 and 5, preserving one shared sample-time cursor for all four capture channels. The expanded C11 capture-pair tests passed locally with `-Wall -Wextra -Werror`.

This completes host-independent packet-to-ring ingestion, not the actual AdaptiveRead USB request/completion callback, timestamp handling or CoreAudio capture delivery.
