# Standard Mbox 2 default alt-3 endpoint map — 15 December 2026

## Executive finding

The full 646-byte configuration descriptor was already captured and parsed during the 19 November read-only interface-6 session. The parsed table is preserved in:

`research/usb-control-transfer-session-2026-11-19.md`, section “Complete configuration descriptor read and offline parse”.

The raw descriptor file was saved locally as `/tmp/mbox2_configuration_descriptor.bin`; the complete parsed interface/alternate/endpoint table is in GitHub. This supersedes the earlier 15 December evidence-gap note, which incorrectly concluded that only the 9-byte header was available.

## Default standard Mbox 2 path

The original driver selects alt 3 by default (Internal clock, AC3 output disabled). Its preference mask enables interfaces 2, 4 and 5 and leaves interface 3 at alt 0.

| Interface | Alternate | Endpoint | Direction | Transfer | Max packet | Role in default path |
|---:|---:|---:|---|---|---:|---|
| 2 | 3 | `0x03` | OUT | Isochronous | 296 bytes | Playback data |
| 2 | 3 | `0x83` | IN | Isochronous | 3 bytes | Feedback |
| 4 | 3 | `0x85` | IN | Isochronous | 296 bytes | Capture stream |
| 5 | 3 | `0x86` | IN | Isochronous | 296 bytes | Capture stream |

The default configuration therefore has three active audio data endpoints (one playback, two capture) plus the playback feedback endpoint. This is consistent with the original driver's two-output/four-input channel calculation: interface 2 supplies the stereo output path; interfaces 4 and 5 supply two stereo input paths.

## Disabled and special paths

- Interface 3 alt 3 has endpoint `0x04` OUT isochronous (296 bytes) and `0x84` IN isochronous (3 bytes). It is disabled by the default preference mask.
- Interface 3 alt 6 has endpoint `0x04` OUT isochronous (192 bytes) and no IN endpoint. The legacy preference code selects alt 6 when AC3 output is enabled, but the `kAltInfo` table's lack of an alt-6 record remains an unresolved inconsistency. The descriptor proves that an interface-3 alt-6 descriptor exists; it does not prove the original service path can select it successfully.

## Linux comparison

The Linux quirk uses alt 2 for:
- interface 2 endpoint `0x03` OUT;
- interface 4 endpoint `0x85` IN.

It ignores interface 5 and does not model the complete original-driver default capture topology. The descriptor shows the same endpoint addresses on alt 2 and alt 3 for the listed PCM interfaces, but alternate-setting metadata and endpoint synchronization properties must still be respected. Linux alt 2 must not be substituted for the original driver's default alt 3 merely because the endpoint addresses overlap.

Source: https://kernel.googlesource.com/pub/scm/linux/kernel/git/torvalds/linux/%2B/b09891598557a0ef408d9a7605e72ed3c67c8c15/sound/usb/quirks-table.h

## Sample-rate request implication

The original interface wrapper obtains the active pipe after applying the alternate setting. Its sample-rate setter reads `bEndpointAddress` from the selected pipe's endpoint descriptor and uses that value in `wIndex`.

The default active data-pipe addresses are therefore known from the parsed descriptor: `0x03`, `0x85`, and `0x86`. The `0x83` feedback pipe is a separate feedback path; do not assume it is a sample-rate control target. The exact set of endpoint requests issued by the engine's sample-rate routine still needs call-graph confirmation.

## Evidence and safety

The descriptor was obtained through ordinary, non-seizing interface-6 access using a standard read-only GET_DESCRIPTOR request. No configuration, alternate setting, endpoint pipe, or device state was changed during that capture. The raw descriptor is not committed to the public project; the parsed table is retained in the research record.

No new USB request or hardware operation was performed for this 15 December analysis.


## Addendum — exact sample-rate SET_CUR target set

The engine call graph now confirms that the 48 kHz endpoint SET_CUR is sent to the three active data endpoints: `0x03`, `0x85`, and `0x86`. Feedback endpoint `0x83` is handled separately by the AsyncWrite feedback helper and is not a sample-rate SET_CUR target. See `research/standard-mbox2-default-sample-rate-request-targets-2026-12-15.md`.


## 18 December 2026 — endpoint synchronization and feedback linkage decoded

The preserved 646-byte configuration descriptor was re-read from the `driverkit-foundation` branch and parsed directly from its base64 Git blob. This is the same descriptor identified by the previously recorded SHA-256 `516938b084725728180d926929a27802d3b327c3b308d6bcb314b38fd56c4827`.

The raw endpoint descriptors for the default alt-3 path are:

| Interface / alt | Endpoint | Raw descriptor | bmAttributes | Sync type | Max packet | bInterval | bRefresh | bSynchAddress |
|---|---|---|---:|---|---:|---:|---:|---:|
| 2 / 3 | `0x03 OUT` | `09 05 03 05 28 01 01 00 83` | `0x05` | Asynchronous | 296 | 1 | 1 | `0x83` |
| 2 / 3 | `0x83 IN` | `09 05 83 01 03 00 01 02 00` | `0x01` | None | 3 | 1 | 2 | `0x00` |
| 4 / 3 | `0x85 IN` | `09 05 85 0D 28 01 01 00 00` | `0x0D` | Synchronous | 296 | 1 | 0 | `0x00` |
| 5 / 3 | `0x86 IN` | `09 05 86 0D 28 01 01 00 00` | `0x0D` | Synchronous | 296 | 1 | 0 | `0x00` |

The feedback relationship is established by the playback data endpoint's `bSynchAddress=0x83`. Preserve the endpoint 0x83 descriptor's raw `bmAttributes=0x01` and usage bits as reported; its feedback role comes from being the endpoint linked by 0x03, not from rewriting its raw descriptor attributes.

The Type-I format descriptor on the active PCM paths reports two channels, three-byte subframes, 24-bit resolution, and continuous 8–48 kHz sample-rate capability. This confirms packed three-byte sample width for alt 3, but does not encode endianness.

### Alt-2 comparison

The same descriptor reports endpoint 0x03 as asynchronous at alt 2 and retains the 0x03-to-0x83 feedback link. However, the alt-2 capture endpoint 0x85 descriptor has `bmAttributes=0x05` (asynchronous), while the alt-3 capture endpoint 0x85 has `bmAttributes=0x0D` (synchronous). Interface 5 follows the same alt-2/alt-3 distinction for endpoint 0x86.

The Linux quirk explicitly configures its alt-2 capture as `USB_ENDPOINT_SYNC_SYNC`, despite the descriptor's alt-2 bmAttributes encoding asynchronous. MboxDIY also assumes a fixed 48-sample-per-USB-frame capture cadence in its alt-2 path. Treat this as a profile-specific descriptor/driver discrepancy requiring explanation; do not silently copy Linux's override or MboxDIY's fixed cadence into alt 3.

### Original driver class mapping cross-check

The decoded original `kAltInfo` metadata confirms the default active classes:
- interface 2 alt 3: `InterfaceType=6` → `AsyncWrite`, `EndianType=0`;
- interface 4 alt 3: `InterfaceType=3` → `AdaptiveRead`, `EndianType=0`;
- interface 5 alt 3: `InterfaceType=3` → `AdaptiveRead`, `EndianType=0`.

`EndianType=0` is now confirmed as big-endian: `CreateAudioInterface()` passes it into `InitStruct`, the base interface copies it to object offset `0x90`, and both active converters choose BE for zero and LE for one. Thus the default alt-3 capture and playback wire format is S24_3BE. This class mapping is consistent with the descriptor's asynchronous playback and synchronous capture split.

The authoritative C++ profile in `protocol/include/mbox2/engine_boot_sequence.hpp` now records the synchronization type, raw usage type, interval, refresh, synchronization address, advertised PCM sample width, and original per-interface implementation mapping. Tests assert these facts. The separate raw table bytes for all 12 `kAltInfo` records are still not archived in this PR branch, so this does not claim every field of every record has been decoded.


## 18 December 2026 — explicit feedback format and refresh cadence

The descriptor link and the USB Audio Class 1.0 specification now establish the standards-based interpretation of the playback synchronization path:

- Playback data endpoint `0x03 OUT` is asynchronous and its standard endpoint descriptor has `bSynchAddress=0x83`.
- Endpoint `0x83 IN` is an isochronous endpoint with synchronization type **No Synchronization**, on the same interface as the playback OUT endpoint. This is the USB Audio Class explicit-feedback arrangement.
- The feedback endpoint's maximum packet size is 3 bytes, matching Apple's full-speed explicit-feedback requirement.
- Its `bRefresh=2` means the feedback value is refreshed every (2^2=4) ms.
- USB Audio Class 1.0 defines the full-speed feedback value as a 3-byte 10.14 fixed-point value representing the average number of audio sample frames per 1 ms USB frame.
- At the nominal 48 kHz rate, that value is (48 	imes 2^{14}=786432=0x0C0000). This is the nominal reference value, not a value measured from the device.

The original driver has a distinct `AsyncFeedback` class, a feedback pipe retained by `AsyncWrite`, and `FeedbackData` passed into its four-frame playback-list initializer. The four-frame submission length coincides with the descriptor's four-millisecond feedback refresh interval. That is a strong design correlation, but the original callback/packet parser still needs direct disassembly before we assert the exact update scheduling or byte decoder.

The original static research identifies `ProcessFeedbackData()` at `0xd1ae` and `CheckForSampleRateChange()` at `0xd206` as fixed-point feedback processing and stability/debounce logic. Their exact shifts, units, accepted range and update behaviour remain unresolved.

MboxDIY does not submit reads on `0x83`; it emits a fixed 48-sample-per-frame playback cadence. That is not a substitute for the original `AsyncWrite` + `AsyncFeedback` path.

Sources:
- [USB Audio Class 1.0, section 3.7.2.2](https://www.usb.org/sites/default/files/audio10.pdf): three-byte 10.14 feedback, association through `bSynchAddress`, and `bRefresh` exponent.
- [Apple TN3190 — USB audio device design considerations](https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations): full-speed explicit-feedback payload is three bytes; no-synchronization is used for explicit feedback endpoints.

The C++ default profile now records the explicit-feedback payload size, 10.14 representation, four-millisecond refresh interval and nominal 48 kHz reference value. It does not yet implement the feedback decoder.
