# Original AsyncWrite request-pool geometry

Date: 2026-12-18

Source: original Digidesign Mbox 2 10.3.9f4 disassembly in the repository's archived Mavericks deep-reference bundle, plus the preserved 646-byte standard Mbox 2 configuration descriptor.

## 1. The 296-byte endpoint is aligned down to 294 bytes

The standard playback endpoint `0x03 OUT` advertises a maximum packet size of 296 bytes. The original `AsyncWrite::FinalizeBuffers` obtains that endpoint maximum and divides it by the six-byte packed stereo S24 sample-frame size. It removes the remainder before storing the usable packet limit:

```text
296 - (296 % 6) = 294 bytes
```

The original `FeedbackIsValidSampleRate` uses this aligned limit (object offset `0x12c`) when checking whether a sample rate fits the playback endpoint. This resolves the earlier uncertainty about that field: it is the whole-sample-frame-aligned packet limit, 294 bytes, not the raw descriptor maximum 296.

Consequences:
- 49 stereo S24 sample frames = 294 bytes and fit;
- 50 stereo S24 sample frames = 300 bytes and do not fit;
- the two remaining bytes in the endpoint's 296-byte descriptor maximum cannot hold another complete six-byte stereo sample frame.

The replacement's `MBOX2_ASYNC_WRITE_MAX_PACKET_BYTES` and `Mbox2FeedbackSampleRateFitsPacket` now use 294 bytes.

## 2. Original request and frame counts

`AsyncWrite::FinalizeBuffers` allocates:
- 100 playback buffer descriptors;
- 100 isochronous completion records;
- 400 isochronous frame records;
- 1176 bytes of payload storage per playback request.

The buffer size is exactly:

```text
4 frames per request × 294 bytes per frame = 1176 bytes
100 requests × 4 frames = 400 frame records
```

`AsyncWrite::UsbFrameListInit` constructs four isochronous frame request entries per batch. `AsyncWrite::CheckForCompletedFrames` advances through the 400-entry circular frame list and calls the submit path at four-frame boundaries. The 100 request/completion slots are therefore a 100-entry pool of four-frame requests, not 100 single-frame requests.

`AsyncWrite::UsbFrameListSubmit` selects the current request descriptor, addresses the corresponding four frame records in the 400-entry list, calls `UsbFrameListInit(..., 4, ...)`, and submits that four-frame segment through the descriptor's asynchronous isochronous submission method. On success it increments the pending-completion count and advances the request index modulo 100. The completion handler decrements that count and returns to `CheckForCompletedFrames`.

The allocation and rotation prove a 100-slot request pool, but they do not alone prove that all 100 slots are simultaneously in flight at startup. The replacement therefore keeps pool capacity and maximum in-flight depth as separate settings.

This is independent of the feedback path's separate 25-entry feedback completion/buffer allocation.

## 3. Replacement implementation

The branch now records the original geometry in `engine_boot_sequence.hpp`:
- aligned playback packet payload: 294 bytes;
- frames per request: 4;
- allocated request/completion pool capacity: 100;
- circular frame-list count: 400;
- payload bytes per request: 1176.

The pool capacity does not by itself prove that all 100 requests are simultaneously in flight. The replacement pool therefore separates its 100-slot capacity from a configurable `maxInFlight` limit. It defaults to the full capacity but can be reduced by the eventual USB engine once the original startup queue depth and desired modern latency are settled.

It also contains `protocol/include/mbox2/async_write_request_pool.h`, a fixed-capacity 100-slot, host-independent request lifecycle model. Each slot holds one four-frame packed-S24 batch and moves through:

```text
FREE → COMPOSING → READY → SUBMITTED → COMPLETED/FAILED → FREE
```

The pool tracks a stream generation and monotonically increasing request ID, rejects stale completions, detects short per-frame transfers, and never blocks waiting for a free slot. All transitions are intended to run on a serialized USB-engine event/control thread; USB completion callbacks should enqueue completion records rather than entering HAL real-time code.

The C11 request-pool test compiled with `-Wall -Wextra -Werror` and passed, including a separate one-in-flight limit test. This is the host-independent pool/lifecycle layer only; no USB request has been submitted and the pool is not yet connected to the macOS USB interface API.

## 4. Implication for adapting Matt's request-pool pattern

Matt's Eleven Rack request-pool architecture is useful as a lifecycle pattern, but its high-speed request count and frames-per-request must not be copied. For Mbox 2, the original driver supplies the more authoritative geometry: 100 requests, four full-speed USB frames per request, 294 bytes maximum packed-S24 payload per frame. The replacement pool follows that geometry while keeping completion handling serialized and non-blocking.
