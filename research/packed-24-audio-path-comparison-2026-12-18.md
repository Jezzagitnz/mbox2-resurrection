# Mbox 2 packed-24 audio path comparison

**Date:** 18 December 2026  
**Branch:** `design/mbox2-integrated-replacement`  
**Scope:** Compare MboxDIY v1.1, Linux Mbox 2 quirk data, and the original Digidesign driver. Static/source review only; no USB operations.

## Executive finding

The strongest cross-source evidence is that the Mbox 2 audio wire format is **signed, packed 24-bit, big-endian PCM (S24_3BE)**. MboxDIY explicitly decodes and encodes three-byte big-endian samples, and the Linux Mbox 2 quirk explicitly advertises `SNDRV_PCM_FMTBIT_S24_3BE` for its alt-2 playback and capture endpoints.

This does **not yet prove** that the original Digidesign driver's default Internal-clock alt-3 profile uses exactly the same sample-byte representation. The original driver's stream-engine code passes float pointers to its interface-service layer, while the hardware-facing conversion point is in the concrete USB interface class. The archived disassembly currently available does not include the bodies of the active default-profile conversion methods.

The implementation decision should therefore be: preserve the known packed-24 BE wire representation as a distinct USB-layer format; do not mistake MboxDIY's float32 CoreAudio representation for the USB format; and do not freeze or change the shared-memory ABI until the original `AdaptiveRead` and `AsyncWrite` conversion methods are inspected.

## 1. MboxDIY v1.1: exact sample conversion

Pinned source: [MboxDIY.c at commit 0d34c7b883e0ecb6caa07e8a72902b5866c594e4](https://github.com/simonwjc/mbox2-macos-driver/blob/0d34c7b883e0ecb6caa07e8a72902b5866c594e4/MboxDIY.c).

### Capture: packed S24_3BE to float32

In `ring_store_frame()`, each stereo sample frame is six bytes. For channel `c`, the three wire bytes are assembled as:

`q[0] << 24 | q[1] << 16 | q[2] << 8`

The result is interpreted as signed 32-bit and arithmetically shifted right by eight bits, giving a sign-extended signed 24-bit integer. MboxDIY scales it by `1 / 8388608.0f` into its float ring.

Consequences:
- byte order is big-endian;
- samples are packed in three bytes, not four;
- sign extension is required;
- the signed 24-bit minimum maps exactly to -1.0;
- the function calculates complete stereo sample frames as `actualBytes / 6` and zero-fills the remainder of its fixed 48-sample USB-frame slot.

### Playback: float32 to packed S24_3BE

In `out_compose()`, MboxDIY:
1. reads two float channels per sample time;
2. clears the source ring slot after consuming it;
3. clamps each float to [-1, +1];
4. rounds `x * 8388607.0f` to an integer;
5. emits the high, middle and low bytes in that order.

This is a three-byte big-endian output representation. Its scale is slightly asymmetric with capture: playback uses +8388607 for both endpoints of the normalized range, while capture divides by 8388608. That is a conversion-policy detail, not evidence that the hardware wire format is different.

### CoreAudio-facing format is separate

MboxDIY's `stream_format()` advertises linear PCM, float, native-endian, packed, 32-bit, two-channel audio. The float arrays are the plug-in-facing ring representation; the USB conversion occurs in the capture and playback routines above.

Do not copy the float ring as proof of the Mbox's USB format.

## 2. MboxDIY transport limitations for this project

MboxDIY is a useful sample-code reference, not a complete implementation of the original four-input profile:

- It selects interface 4 alt 2 / endpoint `0x85` for capture and interface 2 alt 2 / endpoint `0x03` for playback.
- It transfers only one stereo capture pair. It does not activate interface 5 or submit capture transfers on endpoint `0x86`.
- It does send a rate request naming `0x86`, but that does not make a second capture stream active.
- Its playback composer assumes exactly 48 stereo sample frames for every 1 ms USB frame and writes a fixed 288-byte payload per frame.
- The MboxDIY source does not discover or submit transfers on feedback endpoint `0x83`. Its fixed 48-frame playback cadence must not be transplanted into the original default AsyncWrite path without understanding the original feedback loop.

MboxDIY therefore gives us a clear packed-24 conversion example and a useful working stereo-profile reference, but not the full Mbox 2 capture topology or the original asynchronous playback timing model.

## 3. Linux cross-check

The Linux kernel Mbox 2 quirk for VID/PID `0dba:3000` explicitly sets `SNDRV_PCM_FMTBIT_S24_3BE` on:
- interface 2, alt 2, endpoint `0x03` OUT, two channels, asynchronous playback;
- interface 4, alt 2, endpoint `0x85` IN, two channels, synchronous capture.

The quirk ignores interface 5. Its alt-2 profile is therefore a two-input/two-output profile, not the original driver's default four-input profile.

A second independent Linux user report records `/proc/asound/.../stream0` showing `S24_3BE` for both Mbox 2 playback and capture, and notes that little-endian WAV data needs endian conversion when sent directly to the hardware format.

Sources:
- [Linux USB quirk table](https://github.com/torvalds/linux/blob/master/sound/usb/quirks-table.h)
- [Mbox 2 Linux format and stream report](https://wave.hatenablog.com/entry/2021/09/04/080800)

This corroborates packed big-endian 24-bit for the Linux alt-2 profile. It does not settle the original Mac driver's alt-3 format conversion.


## 3a. Hardware configuration-descriptor cross-check

The archived 646-byte descriptor report in `research/usb-control-transfer-session-2026-11-19.md` records the PCM AudioStreaming descriptors as Type I, two-channel audio with a three-byte subframe and 24-bit resolution. The default alt-3 endpoint map also identifies the same three PCM data addresses: playback `0x03`, capture `0x85`, and capture `0x86`, each with a 296-byte maximum packet.

This confirms the **sample width and packed three-byte subframe** at the descriptor level for the Mbox's PCM paths. The descriptor's format fields do not encode the byte endianness. The Linux/MboxDIY sources establish big-endian for alt 2; the original default alt-3 endianness remains to be confirmed from the original driver conversion code or a trustworthy raw-data trace.

The raw 646-byte descriptor is not present in this PR branch, so the enhanced descriptor parser cannot yet be run against the actual hardware bytes from GitHub. The parsed report is the current evidence source.

## 4. Original Digidesign engine: two different representation layers

The original stream-engine disassembly at:
- `research/mavericks-function-reference-20261216T235143Z/audio-input.txt`
- `research/mavericks-function-reference-20261216T235143Z/audio-output.txt`

shows `TransferFromInputInterfaces()` and `TransferToOutputInterfaces()` passing `float*` buffers to `MaudioShDrRayUsbInterfaceService::TransferAudio(float*, unsigned int, unsigned int)`.

The stream-engine code moves samples using scalar single-precision operations (`movss`) and four-byte pointer increments. This establishes a float32 representation at the stream-engine/interface-service boundary.

It does **not** establish float32 on the USB wire. The service method is a dispatcher to the concrete USB interface implementation, where wire-format conversion belongs.

The default standard Mbox 2 profile is:
- interface 2: `AsyncWrite`, playback endpoint `0x03`, feedback endpoint `0x83`;
- interface 4: `AdaptiveRead`, capture endpoint `0x85`;
- interface 5: `AdaptiveRead`, capture endpoint `0x86`.

The previously analysed `AsyncRead::CopyBufferFrameToSample()` uses `memcpy` to place completed USB payload bytes into its sample buffer and contains no explicit endian or bit-depth conversion. However, **AsyncRead is not the capture implementation selected by the standard default profile**. That default uses `AdaptiveRead`, so the AsyncRead finding cannot be used as a substitute for inspecting `AdaptiveRead::TransferAudio()`.

## 5. Required source-level follow-up before changing the ABI

The next original-driver methods to inspect are:

1. `MaudioShDrRayUsbInterfaceAdaptiveRead::TransferAudio()` — default capture pair conversion from the hardware sample buffer into the stream-engine float buffer.
2. `MaudioShDrRayUsbInterfaceAsyncWrite::TransferAudio()` and `TransferAudioPerform()` — default playback conversion from the stream-engine float buffer into the USB output buffer.
3. `AdaptiveRead::CopyInputFrames()` and its buffer-copy helpers — determine whether capture bytes are endian-swapped or repacked before the `TransferAudio()` call.
4. `SetFormat()`, `EndianType`, and the interface factory's `CreateAudioInterface()` arguments — determine whether endian handling is selected per interface/profile.
5. The `AsyncFeedback` path — keep feedback timing separate from PCM sample conversion.

The existing public function-reference packet includes the relevant symbol names, but not all of these function bodies. The exact conversion point and channel byte ordering for the alt-3 default path remain open.

## 6. Implementation consequences

- Keep USB endpoint buffers as packed three-byte samples if alt-3 inspection confirms the same S24_3BE representation.
- Implement endian/sign-extension codec functions independently of the transport ring so they can be tested with fixed byte vectors, including `00 00 00`, `7F FF FF`, `80 00 00`, and `FF FF FF`.
- Do not use native-endian 32-bit integer loads on packed three-byte data.
- Do not treat endpoint max packet size 296 as a fixed payload size. At 48 kHz, 48 stereo sample frames are 288 bytes per millisecond; actual completion lengths and the active feedback/cadence model remain authoritative.
- Keep the two capture endpoints as independent sources until the engine can align both pairs on one sample timeline.
- Do not copy MboxDIY's fixed 48-frame playback cadence or its lack of a feedback-endpoint transfer into the original AsyncWrite implementation.
- Do not force float conversion into the USB transport merely because MboxDIY and the original stream engine use float32 at their CoreAudio/engine boundary. The shared-memory representation remains a separate design decision and should be settled against the chosen HAL stream format and the user's requirement to defer unnecessary conversion.

## Evidence status

**Confirmed:** packed S24_3BE on Linux alt 2; MboxDIY's three-byte big-endian decode/encode; MboxDIY's float32 CoreAudio boundary; original stream-engine float32 interface-service boundary; original default profile uses AdaptiveRead for both capture interfaces and AsyncWrite for playback.

**Not yet confirmed:** the exact original Digidesign alt-3 USB sample representation, the actual AdaptiveRead conversion routine, the actual AsyncWrite conversion routine, and the per-channel byte ordering of the four-input alt-3 stream.

No hardware operations or USB requests were performed for this analysis.


## 7. Original default alt-3 wire endianness and conversion are now confirmed

The full archived disassembly is available in `research/mavericks-deep-reference-20261216T235004Z/mbox2-deep-reference-20261216T235004Z.tar.gz`. The relevant methods were recovered from `main-disassembly.txt`.

### EndianType mapping

`MaudioShDrRayUsbInterfaceService::CreateAudioInterface(InterfaceType, EndianType, SampleBuffer)` constructs the concrete interface class and places the `EndianType` argument into `InitStruct` at offset +8. The base `MaudioShDrRayUsbInterface::initWithStruct()` copies that field to object offset `0x90`.

Both active default-profile converters test that object field:
- value 1 selects little-endian conversion;
- any other value selects big-endian conversion.

The decoded default `kAltInfo` entries have `EndianType=0` for interfaces 2, 4 and 5. Therefore the original default alt-3 profile selects big-endian conversion for both playback and capture.

### Playback conversion

`AsyncWrite::TransferAudioPerform(float*, unsigned int, unsigned int)`:
- checks the configured sample bit depth;
- for 24-bit samples and `EndianType=0`, calls `_ClipFloat32ToSInt24BE`;
- copies the resulting packed bytes into the USB output buffer.

This is the direct original-driver proof that default alt-3 playback is signed, packed 24-bit big-endian PCM.

### Capture conversion

`AdaptiveRead::TransferAudio(float*, unsigned int, unsigned int)`:
- uses the same `EndianType` selector;
- for 24-bit samples and `EndianType=0`, calls `_ConvertSInt24BEToFloat32`.

The helper reads three bytes per sample, sign-extends the 24-bit value, and divides by 8388608.0 to produce float32. `AdaptiveRead::CopyInputFrames()` first copies completed USB payload bytes into the sample ring without byte swapping or widening. Conversion occurs when `TransferAudio()` serves samples to the engine.

### Comparison with MboxDIY

MboxDIY capture uses the same three-byte big-endian sign extension and the same 1/8388608 scaling as the original driver.

MboxDIY playback uses `lrintf(sample * 8388607.0f)`; the original Digidesign `ClipFloat32ToSInt24BE` helper uses its own clipping/rounding implementation and does not simply call MboxDIY's quantizer. Both produce packed S24_3BE, but they should not be assumed bit-identical for every float input.

### First-priority conclusion

The standard Mbox 2 default alt-3 profile is now **confirmed S24_3BE at the USB boundary** for both playback and both capture pairs. The packed-24 codec added to `protocol/include/mbox2/packed_s24_3be.h` is therefore the correct byte codec for the default profile, not merely an alt-2 experiment.

The original driver uses float32 at its stream-engine boundary. The replacement does not have to reproduce that internal representation: keep the USB codec and the HAL/shared-memory representation as separate decisions. The user's request to defer unnecessary float conversion remains compatible with a packed-24 engine transport and a later, explicitly tested HAL boundary conversion.
