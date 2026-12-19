# Original Mbox 2 feedback stability and AsyncWrite fallback path

Date: 2026-12-18

Source: the archived original Digidesign Mbox 2 10.3.9f4 driver disassembly preserved in the repository's Mavericks deep-reference archive. Function addresses below are offsets in the disassembled driver image.

## 1. The stability window is dynamic, not a fixed 248

The original `AsyncFeedback::Start` at `0xcee4` calls `GetFeedbackFrequency()` at `0xcc52`, stores the returned value at object offset `0xf4`, then calculates:

```text
stabilityWindow = 0x100 / feedbackFrequency
```

and stores that value at offset `0xf8`.

`GetFeedbackFrequency()` walks the feedback endpoint's descriptor/property source and reads a byte at offset 7 from the returned descriptor; this strongly matches the Audio endpoint descriptor's `bRefresh` field. If no non-zero value is found, it defaults to 4.

The captured standard Mbox 2 descriptor for feedback endpoint `0x83` is:

```
09 05 83 01 03 00 01 02 00
```

Its fields include:
- endpoint address `0x83 IN`;
- isochronous feedback attributes;
- three-byte maximum payload;
- `bInterval=1`;
- `bRefresh=2`.

The linked playback endpoint `0x03 OUT` has `bInterval=1` and `bSynchAddress=0x83`. The Audio endpoint's `bRefresh=2` corresponds to a four-millisecond refresh interval. The original driver uses the raw value 2 in its window calculation, giving:

```text
0x100 / 2 = 128 feedback callbacks
```

Therefore the earlier shorthand describing a fixed 248-count debounce was incorrect. The threshold is derived from `bRefresh`; for this captured descriptor it is 128. The separate 25-entry feedback isochronous buffer/completion allocation is not the stability window.

## 2. ProcessFeedbackData representation

`AsyncFeedback::ProcessFeedbackData` at `0xd1ae`:
1. reads the three-byte little-endian feedback payload;
2. shifts the 10.14 value left by two, producing the 10.16 scheduler representation;
3. masks it with `0x03fffffc` and stores it at object offset `0xb8`;
4. stores the integer component multiplied by 1000 at `0xbc`;
5. converts the fractional component to thousandths and stores it at `0xc0`.

A zero feedback value clears the 10.16 value and fractional-thousandths field. These fields are then supplied to the sample-rate-change logic.

## 3. CheckForSampleRateChange has two stability tracks

`AsyncFeedback::CheckForSampleRateChange` at `0xd206` calls the registered closest-valid-rate callback (pointer at offset `0xd8`) with the current feedback-derived rate and an output `IOAudioSampleRate`.

It accepts normal callback success and treats `0xe00002ec` (`kIOReturnNoBandwidth`) as a special alternate path. Other callback errors exit the check.

The state machine maintains:
- current rate pair at offsets `0x80/0x84`;
- candidate rate pair at `0x88/0x8c`;
- candidate-rate stability countdown at `0x94`;
- current/candidate mode values at `0x98` and `0x9c`;
- mode stability countdown at `0xa0`;
- published rate pair at `0xa8/0xac`;
- published mode at `0xb0`;
- pending sample-rate-change flag at `0xb4`;
- candidate-change flag at `0x90`;
- dynamic stability window at `0xf8`.

When a candidate rate changes, the rate countdown is loaded from `0xf8`; matching observations decrement it. A separate countdown is loaded when the mode changes. Once the relevant stability condition is met, the object updates its published rate/mode and calls the sample-rate-change callback at pointer offset `0xe0`.

The three mode values are selected by the callback result:
- mode 2: closest-valid-sample-rate callback succeeded;
- mode 3: callback returned `kIOReturnNoBandwidth` and the current feedback-derived rate is non-zero;
- mode 4: callback returned `kIOReturnNoBandwidth` and the current feedback-derived rate is zero.

This is not equivalent to simply counting 128 identical raw feedback packets. The candidate rate is the result of the closest-valid-rate callback, and mode stability is tracked independently.

## 4. The service callbacks and bandwidth validation

`AsyncWrite::FeedbackCallbackGetClosestValidSampleRate` at `0xd96a` delegates to `MaudioShDrRayUsbInterfaceService::GetClosestValidSampleRate`, which dispatches to the underlying engine.

`AsyncWrite::FeedbackIsValidSampleRate` at `0xe962` checks that the requested rate is above 1000 and that:

```text
bytesPerSampleFrame * sampleRate / 1000 <= stored packet/bandwidth limit
```

The comparison uses the engine object's bytes-per-sample-frame field at offset `0x124` and a limit field at `0x12c`. `AsyncWrite::FinalizeBuffers` resolves the runtime value: it rounds the 296-byte endpoint maximum down to a six-byte sample-frame boundary and stores 294 at offset `0x12c`.

`AsyncWrite::FeedbackCallback` at `0xd8f2` uses this bandwidth check. When valid, it copies the feedback data into the active `FeedbackData` state. When invalid, it clears the feedback-Q16 field and copies the stored external sample-rate representation as a fallback.

`AsyncWrite::FeedbackCallbackSampleRateChange` at `0xd98c` does not blindly reconfigure the device. It checks its enable flag, engine state, bandwidth validity and interface state before calling `SetSampleRateFromUsbFrameListHandler` on the service. The service method at `0x43d8` creates a worker thread; that thread enqueues the engine action rather than performing the operation in the feedback callback itself.

## 5. AsyncWrite has two packet-planning modes

`AsyncWrite::UsbFrameListInit` at `0xe19c` builds four isochronous frame requests.

**Feedback-Q16 mode:** when the first `FeedbackData` word is non-zero, it splits the 10.16 value into integer and fractional parts, advances the fractional accumulator at object offset `0x228`, selects integer or integer-plus-one sample frames for each USB frame, multiplies by bytes per sample frame, and writes the per-frame request lengths.

**External-sample-rate fallback mode:** when the first `FeedbackData` word is zero, it derives the per-frame rate from the other `FeedbackData` fields (offsets 4 and 8) and uses a second fractional accumulator at offset `0x22c`, alongside the primary accumulator, to produce the four frame lengths.

The branch's `Mbox2AsyncWriteComposeBatch` currently implements the feedback-Q16 path only. It is now a complete packed-S24 host-independent packet composer, but it still needs the fallback mode and the decoded candidate/mode stability state before it fully mirrors the original controller.

## 6. Consequences for the replacement

1. Do not implement a hard-coded 248-update debounce. Read `bRefresh` from the actual feedback endpoint descriptor; for this device the captured value is 2 and the derived window is 128.
2. Keep the 25 feedback request/completion slots separate from the dynamic stability threshold.
3. Implement two independent candidate stability tracks (rate and mode), not one raw-feedback counter.
4. Treat `kIOReturnNoBandwidth` as the original special branch, not as an arbitrary USB failure.
5. Keep the bandwidth test separate from the descriptor's advertised 8–48 kHz nominal range. The original aligned packet limit at object offset `0x12c` is 294 bytes.
6. Add the external-sample-rate fallback path to the host-independent four-frame packet composer.
7. Keep sample-rate changes off the USB completion and HAL real-time callback paths; the original driver hands the operation to a service worker/engine action.

No hardware operations or USB requests were performed for this analysis.
