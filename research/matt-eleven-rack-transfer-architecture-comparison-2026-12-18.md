# Matt Housley Eleven Rack driver: transfer architecture comparison

**Date:** 18 December 2026  
**Reference repository:** [Matt-Housley/eleven-rack-driver](https://github.com/Matt-Housley/eleven-rack-driver)  
**Reviewed main commit:** `719fe18ea88857a1ef06f63190d6d9d762ae6f62`  
**Scope:** Reuseable macOS user-space engine and shared-ring patterns versus the original Mbox 2 default alt-3 USB profile.

## Executive conclusion

Matt's Eleven Rack driver is a strong reference for the **shape of a modern macOS user-space driver**: a separate USB engine, asynchronous isochronous request pools, completion-driven re-arming, a shared-memory ring, and an AudioServerPlugIn that addresses playback by Core Audio sample time.

Its transport details are not portable to Mbox 2. Eleven Rack is a high-speed, 8-channel/32-bit capture and 6-channel/32-bit playback device. Mbox 2 is full-speed, with two separate synchronous stereo packed-S24_3BE capture endpoints, an asynchronous stereo packed-S24_3BE playback endpoint, and a three-byte explicit feedback endpoint. Mbox 2 also has an explicit no-seize constraint, while Matt's engine falls back to `USBDeviceOpenSeize()`.

The Mbox 2 replacement should reuse the lifecycle and ring principles, not copy the Eleven Rack endpoint topology, request geometry, sample representation, clock controls or ownership fallback.

## 1. Reusable engine patterns

From `ElevenRackBridge/erengine.c`:

- A standalone process owns the USB engine; the AudioServerPlugIn does not perform USB transfers.
- Each request has its own isochronous frame list and data buffer.
- A bounded request pool is kept in flight in each direction.
- Completion callbacks inspect transfer results/actual lengths, account for completed data, and re-arm requests.
- An in-flight counter and a rate-change state machine stop new scheduling, drain outstanding requests, reconfigure, then restart.
- USB event sources are integrated with a run loop; slow setup is performed before scheduling isochronous requests.
- The engine exposes status and diagnostics through shared memory rather than logging from the real-time callback path.
- Shutdown attempts to stop isochronous traffic, return alternate settings to idle and release interfaces cleanly.

Useful Mbox 2 adaptations:
- Keep the USB worker separate from the HAL real-time callback.
- Use preallocated per-request buffers and a bounded completion/re-arm path.
- Track every in-flight request and make rate/profile changes explicit state transitions.
- Track actual completion length and status per endpoint, not just an overall running flag.
- Keep logging and allocation out of time-critical callbacks.
- Make engine health depend on completed transfers and advancing sample time, not merely queued requests.

### Error-handling caveats in the reference

The current Eleven Rack `outDone()` ignores its completion result, and `armOut()` returns on a failed `WriteIsochPipeAsync()` without setting the global stop/error state. Those are not patterns to copy. The Mbox 2 engine should handle both capture and playback completion/submission failures symmetrically and publish a bounded recovery state.

## 2. Request geometry is device-specific

The Eleven Rack engine defines:
- `N_REQ=32` requests per direction;
- `FPR=16` frame-list entries per request;
- `MAX_PKT=512` bytes per frame slot, with the device endpoint max packet noted as 416 bytes;
- high-speed USB, where each frame-list entry is a 125 µs microframe and `FRAME_MS=FPR/8=2 ms`.

Its capture callback reads `frActCount` and advances through a fixed per-frame buffer stride. Its playback path uses a high-speed fractional accumulator, approximately `sampleRate/8000` sample frames per microframe.

None of those constants should be copied into Mbox 2:
- Mbox 2 is full-speed: one 1 ms USB frame, not eight 125 µs microframes.
- Original Mbox 2 `AdaptiveRead` uses two frame records per list.
- Original Mbox 2 `AsyncWrite` uses its own feedback-aware output list.
- At 48 kHz, each Mbox 2 stereo 24-bit capture frame requests 288 bytes, although the endpoint descriptor allows 296.
- Mbox 2 playback packet sizing must follow its explicit 0x83 feedback data and original `AsyncWrite` logic, not an `/8000` microframe accumulator.

The correct request-pool depth for Mbox 2 should be selected from its own completion latency and underrun measurements. Matt's 32 × 16 high-speed queue is a reference for bounded pipelining, not a default queue size.

## 3. The shared-memory ring: the most valuable transferable idea

From `ElevenRackBridge/ERAudioRing.h` and `ElevenRackAudioPlugin.cpp`:

- The shared mapping has a magic value and version; stale/incompatible mappings are rejected.
- Control/status fields are separate from audio arrays.
- 64-bit counters use acquire/release atomic operations.
- Capture is a conventional single-producer/single-consumer ring.
- Playback has a separate **absolute sample-time-addressed** ring: the plugin writes at `mOutputTime.mSampleTime % ringSize`, and publishes the furthest sample time written.
- The engine reads at an absolute playback head, trails the write frontier by a target latency, prebuffers after start/restart and emits silence past the write frontier.
- The AudioServerPlugIn `DoIOOperation()` writes playback by the IO cycle's absolute sample time rather than appending in callback-arrival order.

This is directly relevant to the Mbox 2 HAL path. Preserve the time-addressed playback semantics and versioned shared-memory contract. Do not regress to a FIFO append-only playback queue: multi-client Core Audio WriteMix calls can overlap or arrive out of sequential order.

The current Eleven Rack ring stores float32 audio. That storage type is not a requirement for Mbox 2. The Mbox 2 wire transport is now confirmed as packed S24_3BE; keep the USB representation, shared transport representation and CoreAudio stream format as separate decisions. The shared-memory ABI should not be frozen merely by copying Matt's float arrays.

### Reference driver's own playback warning

`docs/PLAYBACK_DROPOUT_ANALYSIS.md` documents a multi-client playback deficit and identifies the FIFO-versus-time-addressed playback model as the core design issue. The current `main` source already contains `er_out_write_at()` and the plugin calls it from `DoIOOperation()`, while the document's opening status still says the fix is not implemented. Treat that status mismatch as a documentation/source snapshot discrepancy. The broader lesson is still valid: verify multi-client WriteMix sample-time behaviour with a two-client harness; do not assume a ring is correct merely because it is shared memory.

## 4. What is specifically not portable to Mbox 2

| Eleven Rack reference | Mbox 2 requirement |
|---|---|
| High-speed USB, 8 microframes/ms | Full-speed USB, 1 frame/ms |
| Interface 4 capture / interface 3 playback | Interfaces 4 and 5 capture; interface 2 playback |
| 8-channel 32-bit capture / 6-channel 32-bit playback | Two stereo packed-24 BE capture pairs / stereo packed-24 BE playback |
| 16 microframes per request | Original AdaptiveRead: 2 frames/list; AsyncWrite: its own feedback-aware list |
| 32-bit word de-interleave and carry buffer | Three-byte signed BE sample codec; no 32-bit wire-word alignment |
| `gOutAccum += rate/8000` playback cadence | Explicit full-speed feedback endpoint 0x83, 3-byte 10.14 samples/frame, refresh every 4 ms |
| UAC2 clock source and clock-validity controls | Original Mbox 2 vendor handshake and UAC1 endpoint SET_CUR path |
| `USBDeviceOpenSeize()` fallback | Ordinary non-seizing ownership only; no forced takeover |

Matt's engine also retunes its device clock to follow the Core Audio rate. The Mbox 2 clock path and firmware handshake are different; only the safe drain/reconfigure state-machine pattern is reusable.

## 5. Recommended Mbox 2 adaptation

1. Keep the engine as a separate user-space process and keep USB ownership out of the HAL plugin.
2. Implement the original Mbox 2 alt-3 profile explicitly: interface 2 AsyncWrite + feedback 0x83, interface 4 AdaptiveRead, interface 5 AdaptiveRead.
3. Use independent request pools/rings for playback, feedback, capture pair A and capture pair B. Do not let one capture pair's completion status hide the other.
4. Use the original Mbox 2 packet geometry and feedback interpretation. The 48 kHz capture request is 288 bytes per 1 ms frame; playback follows explicit feedback, not a fixed nominal cadence.
5. Preserve a shared sample-time model. The capture engine should expose a minimum-ready watermark across both capture rings; the HAL output ring should be absolute-sample-time-addressed.
6. Make the shared-memory ABI versioned and include independent states for device detected, interface ownership, handshake complete, endpoint configured, transfers completing, sample time advancing and audio healthy.
7. Defer float32 conversion until the selected HAL stream format requires it. The USB engine should keep the confirmed packed S24_3BE codec independent of that choice.
8. Do not copy the Eleven Rack `USBDeviceOpenSeize()` fallback or any device-specific interface/endpoint/clock assumptions.

## Source locations reviewed

At commit `719fe18ea88857a1ef06f63190d6d9d762ae6f62`:
- `ElevenRackBridge/erengine.c`: request pool, completion callbacks, `armIn`, `armOut`, rate-follow drain/reconfigure, device open and interface setup.
- `ElevenRackBridge/ERAudioRing.h`: shared-memory ABI, atomic counters, capture FIFO and time-addressed playback helpers.
- `ElevenRackAudioPlugin/ElevenRackAudioPlugin.cpp`: `GetZeroTimeStamp`, `DoIOOperation`, sample-time-indexed playback writes.
- `docs/PLAYBACK_DROPOUT_ANALYSIS.md`: multi-client playback diagnosis and acceptance harness.

No Mbox 2 hardware operations or USB requests were performed for this comparison.
