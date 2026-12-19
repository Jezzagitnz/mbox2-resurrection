# Original AdaptiveRead capture path and paired-input alignment

**Date:** 18 December 2026  
**Branch:** `design/mbox2-integrated-replacement`  
**Scope:** Standard Mbox 2, Internal clock, default alt-3 capture on interfaces 4 and 5. Static disassembly and descriptor review only; no hardware operations.

## Executive conclusion

The original default four-input capture path is two independent `AdaptiveRead` instances:
- interface 4 / endpoint `0x85 IN`;
- interface 5 / endpoint `0x86 IN`.

Each endpoint carries one two-channel, packed S24_3BE stream. The original driver requests **288 bytes per 1 ms USB frame at 48 kHz**, not the descriptor's full 296-byte maximum. It submits two isochronous frames per `AdaptiveRead` frame list. The completion path copies actual USB bytes into a per-interface sample ring, zero-fills a short packet to the expected length and reports an underrun, then the engine-facing `TransferAudio()` converts signed packed 24-bit big-endian samples to float32.

The engine does not read the two capture pairs independently at arbitrary offsets. It obtains the lowest available sample-frame count across active interface services and requests the same sample-frame range from each service before interleaving their channels. This is the original alignment strategy. It is a common sample-frame watermark, not a per-interface resampler or offset-correction algorithm.

## 1. Capture interface selection

The decoded `kAltInfo` records select:
- interface 4 alt 3 → `AdaptiveRead`, `EndianType=0`;
- interface 5 alt 3 → `AdaptiveRead`, `EndianType=0`.

The configuration descriptor reports:
- endpoint `0x85` on interface 4 alt 3, synchronous isochronous IN;
- endpoint `0x86` on interface 5 alt 3, synchronous isochronous IN;
- two channels per endpoint;
- three-byte subframes and 24-bit resolution;
- 296-byte maximum packet size per endpoint.

The AC AudioStreaming general descriptors link interface 4 to terminal ID 2 and interface 5 to terminal ID 4. The corresponding physical input terminals (IDs 1 and 3) both use terminal type `0x0601`, which the USB Terminal Types specification defines as **Analog connector**, not Digital Audio Interface. They have two channels and the same FL/FR channel configuration. The descriptors therefore do not identify one pair as analogue and the other as S/PDIF. The physical pair mapping is established by combining the original engine order with the Mbox 2 Getting Started Guide. `RayEngine::CreateStreams()` walks the original `kStreamInterface` array in interface order, the input stream receives interface 4 before interface 5, and `TransferFromInputInterfaces()` appends each service's channels in collection order. The guide's default I/O Setup labels input channels 1–2 as Analog L/R and channels 3–4 as S/PDIF L/R. Therefore the original engine buffer maps interface 4 to analogue inputs 1–2 and interface 5 to S/PDIF inputs 3–4. This reveals a semantic descriptor mismatch: the S/PDIF input terminal (ID 3) is incorrectly labelled as an analog connector (`0x0601`) instead of S/PDIF (`0x0605`). See the [USB Terminal Types specification](https://www.usb.org/sites/default/files/termt10.pdf#page=10), [Mbox 2 Getting Started Guide, I/O Setup](https://warehousesound.com/r/digidesignMbox2manual.pdf#page=34) and [channel layout screenshot](https://warehousesound.com/r/digidesignMbox2manual.pdf#page=24).

## 2. Packet geometry: 296 is capacity, not the 48 kHz request

The original base `CalculateEngineBufferSizeInBytes()` at `0x17ba` computes the per-USB-frame request size from:
- sample rate divided by 1,000 USB frames per second;
- bytes per audio sample frame.

For the alt-3 stereo 24-bit endpoint, one audio sample frame is:

`2 channels × 3 bytes = 6 bytes`

At 48 kHz:
- 48 sample frames per 1 ms USB frame;
- `48 × 6 = 288 bytes` requested per USB frame;
- the endpoint descriptor's 296 bytes is only the maximum capacity.

For fractional rates, the original method reserves room for one extra sample frame in the largest packet:
- 44.1 kHz: nominal 44 sample frames = 264 bytes;
- maximum packet for the fractional frame = 270 bytes;
- the code computes the fractional insertion interval from the rate remainder (10 USB frames at 44.1 kHz).

The `AdaptiveRead::UsbFrameListSubmit()` method at `0xf832` builds two frame records per submission and sets each `frReqCount` from the calculated request size. The completion handler at `0xfaec` copies completed data and re-submits the next frame list while capture remains active.

The C++ profile now records the 2-frame list size, six bytes per sample frame, 288-byte nominal 48 kHz packet and 296-byte descriptor maximum. Its pure tests also verify 44.1 kHz's 264/270-byte geometry.

## 3. Completion, raw ring copy and underrun handling

`AdaptiveRead::CopyInputFrames(int)` at `0xfbb8`:
1. locks the per-interface sample-ring state;
2. examines completed isochronous frame records and their actual byte counts;
3. copies the USB payload bytes into that interface's sample ring, handling ring wrap with split copies;
4. when the packet is shorter than the expected frame size, zero-fills the missing portion and reports hardware error `0xe00002e7`;
5. advances the per-interface sample-frame count using bytes received and bytes per audio sample frame;
6. releases the ring lock.

This routine performs no endian swap and no 24-to-32-bit widening. The wire bytes remain packed S24_3BE in the capture ring.

The active 48 kHz path has no fractional sample insertion. The class also contains fractional-sample detection/test-pattern routines for non-integral samples-per-USB-frame rates such as 44.1 kHz.

`UsbResetIfTooManyUnderruns()` tracks repeated capture underruns and eventually requests sample-rate recovery through the service callback. It is not evidence that ordinary packet-size capacity should be requested for every frame.

## 4. Conversion to the engine buffer

`AdaptiveRead::TransferAudio(float*, unsigned int, unsigned int)` at `0x101da`:
- verifies the interface is in the streaming state;
- checks the requested sample range against the ring-buffer availability and wrap boundary;
- calls `CopyInputFrames()` when it needs more completed capture data;
- for 24-bit samples and `EndianType=0`, calls `_ConvertSInt24BEToFloat32`.

The helper reads three big-endian bytes per sample, sign-extends the 24-bit value and divides by 8388608.0. This confirms the USB-to-engine conversion path independently of MboxDIY.

## 5. How the two capture pairs are kept on one timeline

The stream method `GetLowestSampleFrameCount()` at `0x926a` iterates the active interface services, obtains each service's sample-frame count, and retains the minimum.

`TransferFromInputInterfaces()` at `0x9baa` then:
- iterates the active/streaming input services;
- calls each service's `TransferAudio()` using the same requested starting sample-frame index and frame count;
- copies each service's channels into the combined engine buffer at the next channel offset.

This means the engine consumes only the range available from the slowest active capture interface and gives both pairs the same sample-frame coordinates. It interleaves the two stereo services in service-collection order. The exact physical analogue-versus-S/PDIF channel labels are not present in the descriptors and remain an explicit mapping question.

On first capture data, each `AdaptiveRead` calls `TakeFirstTimeStamp()`. That forwards the USB completion timestamp (with the driver's 1 ms adjustment) to the shared engine `TakeTimeStamp()` path. The engine maintains a common wrap/timestamp state; it does not perform an independent resampling or measured offset correction for each input interface in the functions inspected.

Therefore the original design assumes the two synchronous capture endpoints share the same device sample clock and maintains a common frame-count watermark. A replacement should preserve that invariant, expose pair-specific completion/underrun status, and refuse to declare four-channel capture healthy unless both pair rings are advancing.

## 6. Replacement-driver consequences

1. Keep interfaces 4 and 5 as separate USB capture sources, each with its own isochronous request pool and ring.
2. Request 288 bytes per 1 ms frame at 48 kHz; do not blindly request 296 bytes because that is only descriptor capacity.
3. Keep the raw USB ring packed S24_3BE; convert only at the chosen HAL boundary if the selected stream format requires it.
4. Track actual completion lengths. Short packets need explicit underrun accounting; do not silently treat missing samples as valid data.
5. Maintain a shared sample-frame timeline and a minimum-ready watermark across both capture pairs. Do not let one pair advance the combined four-channel stream past the other.
6. Preserve per-interface timestamps and report pair skew/underruns. The legacy code relies on synchronous endpoints and a shared timestamp/frame-count model; it does not contain a modern independent resampler for pair alignment.
7. Preserve the confirmed channel map: interface 4 = analogue inputs 1–2; interface 5 = S/PDIF inputs 3–4. Keep these logical channel labels separate from the USB endpoint addresses.

## Disassembly references

Archived source packet: `research/mavericks-deep-reference-20261216T235004Z/mbox2-deep-reference-20261216T235004Z.tar.gz`, especially `main-disassembly.txt`.

- `AdaptiveRead::UsbFrameListSubmit()`: `0xf832`
- `AdaptiveRead::UsbFrameListHandler()`: `0xfaec`
- `AdaptiveRead::CopyInputFrames()`: `0xfbb8`
- `AdaptiveRead::TransferAudio()`: `0x101da`
- `AdaptiveRead::IsFractionalSamplePresent()`: `0x1014c`
- base `CalculateEngineBufferSizeInBytes()`: `0x17ba`
- stream `GetLowestSampleFrameCount()`: `0x926a`
- stream `TransferFromInputInterfaces()`: `0x9baa`
- base `TakeFirstTimeStamp()`: `0x2556`
- engine `TakeTimeStamp()`: `0x7642`

No hardware operations or USB requests were performed for this analysis.


## 7. Packed-24 pair-ring implementation groundwork

The branch now contains `protocol/include/mbox2/packed_s24_capture_pair.h` and `protocol/tests/packed_s24_capture_pair_tests.c`.

This is an engine-private, pointer-free ring state plus caller-supplied slot arrays. Each interface ring stores a six-byte packed S24_3BE stereo frame. The two rings share one consumer-owned read cursor, so they cannot acquire independent read offsets. The pair reader:
- calculates readiness as the minimum available sample-frame count across interface 4 and interface 5;
- copies the same absolute sample-frame range from both rings into a 12-byte quad frame, interface 4 first and interface 5 second;
- advances the single shared read cursor only after both pairs have been copied.


A full ring is reported as a capture discontinuity. The producer does not silently compress sample time by dropping a frame and continuing; the engine must stop/restart the paired capture generation before resuming. This is distinct from a short USB packet, which the original `AdaptiveRead` handles by zero-filling the missing bytes and reporting an underrun.

The C11 pair-ring test compiled with `-Wall -Wextra -Werror` and passed. It covers unequal producer progress, min-ready watermark, paired reads, channel-pair order across ring wrap, full-ring detection and stale generation. The helper is not yet connected to USB transfers or the existing float32 shared-memory ABI.


## 8. AdaptiveRead packed-packet ingestion implementation

The branch now adds `Mbox2PackedCaptureRingPushIsochPacket()` to `packed_s24_capture_pair.h`.

It accepts one completed isochronous packet's raw bytes, actual byte count and expected sample-frame count. It:
- validates the expected payload against the 49-frame / 294-byte packed-S24 packet ceiling;
- reserves space for the entire expected packet before writing any frames;
- copies the actual packed S24_3BE bytes without endian or width conversion;
- zero-fills every missing byte through the expected frame count;
- commits the packet's complete sample-frame range with one release-store;
- increments a per-interface underrun counter and returns `MBOX2_PACKED_CAPTURE_UNDERRUN` when the actual transfer is short;
- returns FULL without partial packet insertion if the ring cannot fit the complete expected packet.

The existing pair reader then exposes only the common minimum-ready range from interfaces 4 and 5. The C11 capture-pair test now covers full packet ingestion, a short 48-frame packet with three zero-filled trailing frames, paired four-channel readout and rejection of a packet longer than its expected request. It compiled locally with `-Wall -Wextra -Werror` and passed.

This is the host-independent AdaptiveRead ring-ingestion stage. It is not yet connected to IOUSB isochronous completion callbacks, USB timestamps or the original sample-rate-change worker.


## 9. Descriptor terminal-type correction — 20 December 2026

The previous wording incorrectly called terminal type `0x0601` “Digital Audio Interface”. The official USB Terminal Types Release 1.0 defines:
- `0x0601` = Analog connector;
- `0x0602` = Digital audio interface;
- `0x0605` = S/PDIF interface.

The physical channel mapping established above means the analogue input terminal is correctly labelled, but the S/PDIF input terminal is not. The corresponding S/PDIF output terminal is also declared as `0x0601` rather than `0x0605`. This is a descriptor semantic mismatch, not proof of the zero-stream cause. See the [UAC1 terminal-type audit](uac1-descriptor-clock-topology-audit-2026-12-20.md).
