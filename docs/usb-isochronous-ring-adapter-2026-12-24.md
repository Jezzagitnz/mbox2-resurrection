# USB isochronous completion to packed-ring adapters

## Purpose

The asynchronous IOUSBHost wrapper returns copied per-transaction metadata and payload on a non-real-time completion queue. This note defines the next bounded step: adapting those completed transactions to the engine's packed-S24 rings before the shared float32 transport bridge runs.

The adapter lives in `protocol/include/mbox2/usb_packet_ring_adapter.h`. It does not open USB interfaces, enqueue requests, select alternate settings, or call CoreAudio. It is a pure in-memory boundary and is safe to exercise in CI.

## AdaptiveRead capture completion

`Mbox2AdaptiveReadCaptureCompletionPushCaptureRing` accepts one two-frame AdaptiveRead completion and one destination capture ring (interface 4 or interface 5).

- It validates generation, aggregate transfer status, frame count, payload bounds, requested byte counts and transferred byte counts before writing anything.
- It preflights total ring capacity for both USB frames. A full ring rejects the entire completion without committing half a request.
- A successful frame copies its actual packed S24_3BE bytes.
- A short frame copies the received prefix and zero-fills missing bytes to preserve the requested sample timeline.
- A frame-level error publishes a fully zero-filled frame range, preserving the request's expected sample count.
- An aggregate transfer failure is reported separately and is not silently converted to valid audio.
- It reports the number of sample frames containing zero-filled bytes, including a partially received six-byte sample frame.

Interface 4 and interface 5 still complete independently. The existing paired-capture cursor only exposes the common absolute sample range, preventing one capture pair from being consumed ahead of the other.

## Playback packet construction

`Mbox2PackedPlaybackRingCopyUSBPacket` reads an absolute sample-time range from the packed playback ring and copies the six-byte stereo S24_3BE frames into one contiguous USB OUT payload.

- The caller supplies the exact first sample time and frame count.
- Missing sample times become digital silence and are counted.
- Destination capacity, generation and packet-size bounds are checked.
- The helper does not guess USB frame scheduling; the IOUSBHost transport still receives an explicit first USB frame number.

## Threading and ownership

These helpers run on the serialized USB engine worker after IOUSBHost has completed and copied the request result. They must not run on the AudioServerPlugIn real-time callback. They allocate no memory and use fixed-size bounded work.

The next integration layer must connect:
1. The two IOUSBHost capture completions to the respective packed capture rings.
2. The paired capture drain to the shared four-channel float32 FIFO.
3. CoreAudio's absolute-sample-time playback writes through the float32-to-packed ring bridge.
4. The packed playback packet helper to scheduled interface-2 OUT requests.

This is now a tested in-memory adapter layer, not yet a live USB-to-HAL engine. Interface ownership and AudioServerPlugIn class-driver inhibition remain separate gating problems.
