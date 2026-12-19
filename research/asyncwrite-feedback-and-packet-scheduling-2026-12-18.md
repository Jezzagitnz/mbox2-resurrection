# Original AsyncFeedback and AsyncWrite playback scheduling

**Date:** 18 December 2026  
**Branch:** `design/mbox2-integrated-replacement`  
**Scope:** Standard Mbox 2 default alt-3 asynchronous playback endpoint `0x03 OUT` and linked explicit-feedback endpoint `0x83 IN`. Static disassembly only; no hardware operations.

## Executive conclusion

The original Digidesign driver does not simply send 48 samples on every USB frame. It polls the three-byte feedback endpoint, decodes the full-speed USB Audio Class 1.0 10.14 feedback value, converts it to a 10.16 samples-per-USB-frame value, and passes that `FeedbackData` to `AsyncWrite::UsbFrameListInit()`. The output builder uses the fractional value to determine each frame's sample count and therefore its exact packed-24 byte request size.

The original `AsyncFeedback` path polls one 3-byte feedback packet per 1 ms USB frame, using a 25-slot rotating frame/completion buffer. The endpoint descriptor's `bRefresh=2` describes a four-millisecond feedback-value refresh interval; it is not the host's one-millisecond isochronous poll interval.

## 1. Feedback endpoint and host polling

Descriptor facts for interface 2 alt 3:
- data endpoint `0x03 OUT`: asynchronous isochronous, `bSynchAddress=0x83`;
- linked endpoint `0x83 IN`: isochronous, no synchronization, 3-byte maximum packet, `bInterval=1`, `bRefresh=2`.

Original disassembly:
- `AsyncFeedback::FinalizeBuffers()` at `0xd562` allocates a 25-entry frame/completion/buffer list.
- `AsyncFeedback::UsbFrameListSubmit()` at `0xcf70` sets `frReqCount=3`, clears `frActCount`, and submits one isochronous IN frame through the original low-latency read path.
- It advances a frame-list index modulo 25.
- `AsyncFeedback::UsbFrameListHandler()` at `0xd48c` re-submits the next feedback read, passes the returned buffer to `ProcessFeedbackData()`, and calls `CheckForSampleRateChange()`.

Thus the original host schedules one feedback read per USB frame (1 ms). The descriptor's `bRefresh=2` means the device refreshes the feedback value every four frames; the host may observe repeated values between device updates.

## 2. Exact feedback decoding

`AsyncFeedback::ProcessFeedbackData(unsigned char*)` at `0xd1ae` performs these operations:

1. Loads the three-byte feedback payload as a little-endian 24-bit value (the fourth byte in the local 32-bit load is padding).
2. Shifts the raw value left by two bits.
3. Masks with `0x03FFFFFC`.
4. Stores the result at object offset `0xb8`.

This converts the USB Audio Class full-speed 10.14 samples-per-1-ms-frame value into a 10.16 fixed-point samples-per-frame value for the playback scheduler.

The method also derives whole and fractional sample-rate components at offsets `0xbc` and `0xc0` for the clock-change/stability path. The exact original field types are retained as a `FeedbackData` structure; the replacement should use the raw Q16 samples-per-frame value for packet sizing rather than rounding it to an integer rate.

Reference examples:
- 48.000 samples/frame: USB bytes `00 00 0C` → raw 10.14 `0x0C0000` → Q16 `0x00300000`.
- A rounded 44.1 samples/frame value `0x0B0667` → Q16 `0x002C199C`; a fractional accumulator distributes 44/45 sample frames across USB frames instead of forcing 44 every frame.

## 3. Feedback stability and sample-rate changes

`AsyncFeedback::Start()` at `0xcee4` calls `GetFeedbackFrequency()` and sets the stability threshold to `0x100 / feedbackFrequency`. The getter at `0xcc52` reads a byte at offset 7 from the feedback endpoint descriptor source (strongly matching `bRefresh`), defaulting to 4 if absent. For this Mbox 2 descriptor, endpoint `0x83` has `bRefresh=2`, so the original threshold is **128 callbacks**, not 248. The 25 feedback request/completion slots are a separate allocation.

`AsyncFeedback::CheckForSampleRateChange()` at `0xd206` calls a closest-valid-rate callback and accepts either success or the special `kIOReturnNoBandwidth` result. It tracks two separate stability paths:
- candidate rate pair at `0x88/0x8c`, with countdown at `0x94`;
- candidate mode at `0x9c`, with countdown at `0xa0`;
- both countdowns reload from the dynamic threshold at `0xf8`;
- published rate/mode live at `0xa8/0xac` and `0xb0`;
- `0xb4` records a pending mode-side change, and the stable-change callback is reached through the function pointer at `0xe0`.

The candidate is the rate returned by the service callback, not simply the raw feedback word. Modes 2, 3 and 4 distinguish a successful closest-valid-rate result from the two `kIOReturnNoBandwidth` cases (non-zero feedback and zero feedback). Therefore a replacement must not implement this as one fixed counter over identical raw packets. The complete field-level analysis is in [original feedback stability and fallback path](original-feedback-stability-and-fallback-path-2026-12-18.md).

## 4. AsyncWrite packet sizing

`AsyncWrite::UsbFrameListInit()` at `0xe19c` receives the feedback data structure. When feedback is present, it uses the integer and fractional samples-per-USB-frame components to compute the sample-frame count for each output USB frame. It maintains fractional state across frames, multiplies the sample-frame count by bytes per audio sample frame, and writes the resulting byte count to each isochronous frame's `frReqCount`.

When no feedback data is available, the method has a fallback path based on the configured sample-rate whole/fractional fields. The normal active path is feedback-driven.

The output sample format is stereo packed S24_3BE, so bytes per sample frame are six:
- 48 sample frames → 288 bytes;
- 44 sample frames → 264 bytes;
- 45 sample frames → 270 bytes.

The endpoint descriptor maximum is 296 bytes, but original `AsyncWrite::FinalizeBuffers` rounds it down to a whole six-byte stereo S24 frame: 294 usable bytes. It can therefore carry 49 sample frames per USB frame, and a small positive clock deviation above nominal 48.0 frames/ms must not be rejected merely because it occasionally schedules 49 frames.

`AsyncWrite::CheckForCompletedFrames()` at `0xe3ca` advances the frame-list index through a 400-frame circular list and triggers another `UsbFrameListSubmit()` on each four-frame boundary. The four-frame playback batch is consistent with, but not proof of a direct lockstep relationship to, the feedback endpoint's four-millisecond refresh.

## 5. MboxDIY difference

MboxDIY's alt-2 playback composer always emits 48 stereo sample frames (288 bytes) per 1 ms USB frame. It does not read endpoint `0x83` or adapt packet sample counts from feedback. That can be a useful nominal-rate demonstration, but it is not the original Mbox 2 `AsyncWrite` scheduling algorithm and should not be copied into the default alt-3 path.

## 6. Replacement-driver consequences

1. Read exactly three bytes from endpoint `0x83`; only decode when the completion reports the expected length and success status.
2. Decode little-endian 10.14 feedback and shift left two bits to the original 10.16 samples-per-USB-frame representation.
3. Keep the Q16 fractional accumulator across USB frames; do not round feedback to an integer samples-per-frame value.
4. Multiply each frame's sample count by six bytes per stereo S24_3BE sample frame to obtain the playback `frReqCount`.
5. Keep the latest valid feedback value and implement the original two-track candidate/mode stability logic, with the threshold derived from endpoint `bRefresh` (128 callbacks for this descriptor). Do not let a single anomalous feedback packet reconfigure the engine.
6. Preserve a nominal-rate fallback only as an explicit degraded mode; distinguish it from feedback-locked operation in engine health.
7. Keep the feedback transfer pool independent from the playback data request pool and account for completion errors on both.
8. Do not copy MboxDIY's fixed 48-frame cadence or Matt Eleven Rack's high-speed microframe accumulator.

## Implementation groundwork

The branch now contains:
- `protocol/include/mbox2/feedback_10_14.h`: three-byte little-endian 10.14 to Q16 decoder, broad plausibility bounds around the descriptor's 8–48 kHz range, fractional sample-frame accumulator and transactional four-frame packet planner. The upper bound is 48.5 sample frames/ms; the original sample-frame-aligned playback packet limit is 294 bytes (296-byte descriptor maximum rounded down to a multiple of six).
- `protocol/include/mbox2/packed_s24_frames.h`: common six-byte stereo and twelve-byte four-channel packed frame types.
- `protocol/include/mbox2/packed_s24_playback_ring.h`: absolute-sample-time packed S24_3BE playback ring, with per-slot sequence/sample-time tags, stale-write rejection and zero-fill on missing samples.
- `protocol/include/mbox2/async_write_batch.h`: integrated host-independent composer that turns feedback plus four consecutive playback-ring ranges into four packed-24 USB frame buffers. It commits the fractional accumulator and sample time only after all four packets have been composed successfully.
- `protocol/tests/feedback_10_14_tests.c`, `packed_s24_playback_ring_tests.c`, `async_write_batch_tests.c`, `async_write_request_pool_tests.c` and `feedback_stability_tests.c`: nominal 48 kHz, fractional 44.1 kHz, 48.5-frame/ms clock drift, 49-frame/294-byte packets, missing-sample silence, stale generation, stale sample-time, dynamic 128-observation rate/mode stability, bandwidth-gate and external-rate fallback tests.
- CMake registration for the C11 tests;
- `engine_boot_sequence.hpp` metadata for the one-millisecond poll, 25 feedback slots, four-millisecond refresh, 10.14 wire format and 10.16 scheduler value, plus four-frame AsyncWrite batches.

The C11 feedback, packed playback-ring, integrated AsyncWrite-composer, 100-slot request-pool and feedback-stability tests compiled with `-Wall -Wextra -Werror` and passed. The branch now has both host-independent packet-composition modes: feedback-Q16 and the original external-sample-rate fallback. The fallback uses the fields-4/8 rate pair and the two original accumulators, with tests for 44.1 kHz cadence, one-shot Q16 carry, packed batch output and transactional rejection. The behavioral model of the original two-track stability countdown/mode mapping is also present. None of these pieces is yet wired to the actual USB request/completion callbacks or the service's closest-valid-rate callback.

## Disassembly references

Archived packet: `research/mavericks-deep-reference-20261216T235004Z/mbox2-deep-reference-20261216T235004Z.tar.gz`, `main-disassembly.txt`.

- `AsyncFeedback::UsbFrameListSubmit()`: `0xcf70`
- `AsyncFeedback::ProcessFeedbackData()`: `0xd1ae`
- `AsyncFeedback::Start()`: `0xcee4`
- `AsyncFeedback::GetFeedbackFrequency()`: `0xcc52`
- `AsyncFeedback::CheckForSampleRateChange()`: `0xd206`
- `AsyncFeedback::UsbFrameListHandler()`: `0xd48c`
- `AsyncFeedback::FinalizeBuffers()`: `0xd562`
- `AsyncWrite::UsbFrameListInit()`: `0xe19c`
- `AsyncWrite::UsbFrameListHandler()`: `0xe2f8`
- `AsyncWrite::CheckForCompletedFrames()`: `0xe3ca`

No hardware operations or USB requests were performed for this analysis.
