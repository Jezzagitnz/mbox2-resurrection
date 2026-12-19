# MboxDIY USB path versus original Mbox 2 topology — 18 December 2026

## Purpose

This note isolates what MboxDIY actually does at the USB layer, what it publishes to CoreAudio independently, and where it differs from the original Digidesign driver's default internal-clock topology. It is intended to guide the next driver implementation work; it does not authorise a hardware test.

Pinned MboxDIY source: `simonwjc/mbox2-macos-driver` commit `0d34c7b883e0ecb6caa07e8a72902b5866c594e4` (v1.1, MIT).

## 1. MboxDIY's actual USB sequence

The source's `usb_start()` and helper functions show this order:

1. Match VID `0x0dba`, PID `0x3000` as `IOUSBHostDevice`.
2. Query `IOUSBDeviceInterface320`; ordinary `USBDeviceOpen()`.
3. Poll Linux-style status using `bmRequestType=0xC0`, `bRequest=0x85`, `wValue=1`, `wIndex=0`, `wLength=18`; READY is response byte 0 = `0x02`.
4. Continue even when READY was not received.
5. Call `SetConfiguration(1)`.
6. Open capture interface 4 and playback interface 2 with ordinary `USBInterfaceOpen()`.
7. Select interface 4 alternate 2.
8. Send three endpoint rate requests at 48 kHz: `bmRequestType=0x22`, `bRequest=0x01`, `wValue=0x0100`, `wLength=3`, `wIndex=0x85`, then `0x86`, then `0x03`; data `80 BB 00`.
9. Discover isochronous pipe `0x85 IN` on interface 4 and start capture.
10. Attempt playback setup: select interface 2 alternate 2, find isochronous `0x03 OUT`, then start playback if that setup succeeds.

Important code-quality limitation: the control helper returns an IOReturn, but the READY loop decides from response byte 0 without validating the returned byte count, and the three sample-rate request results are ignored. The implementation does not perform a GET_CUR readback there.

## 2. MboxDIY is not the four-input driver

Its active transport is:

| Direction | Interface | Alternate | Endpoint | Transport |
|---|---:|---:|---:|---|
| Capture | 4 | 2 | `0x85 IN` | Isochronous, stereo, packed 24-bit big-endian |
| Playback | 2 | 2 | `0x03 OUT` | Isochronous, stereo, packed 24-bit big-endian |
| Second capture pair | 5 | Not selected | `0x86 IN` rate request only | No interface-5 open, alternate selection or isochronous transfer in MboxDIY |

The code explicitly opens interfaces 4 and 2. It does not open interface 5. It does not submit isochronous reads on endpoint `0x86`. Thus the `0x86` SET_CUR request is not evidence that the second input pair is streaming. Its purpose/effect in this stereo implementation remains unexplained; preserve it as a source observation, not as a proven requirement for the full driver.

MboxDIY's `CAP_ALT=2` and `PLAY_ALT=2` are its Linux-style stereo profile. Do not transplant that profile into the original driver's default Internal-clock mode.

## 3. What MboxDIY publishes to CoreAudio

The AudioServerPlugIn property implementation hard-codes two stream object IDs:
- input stream object 3;
- output stream object 4.

Its `device_streams()` returns those IDs from the requested input/output scope. The device property list and stream properties are independent of the USB worker's success. The device reports `DeviceIsAlive=1`; stream objects report a fixed stereo format and 48 kHz; the device has two channels per stream. The USB worker separately attempts capture/playback and sets a connection flag only after capture setup and transfer submission.

This establishes an important architectural fact: **MboxDIY's CoreAudio stream publication is not proof that its USB interface setup or transfers succeeded.** Its two visible CoreAudio streams are a static HAL topology; the hardware worker is a separate, fallible activity. This is the correct conceptual separation to retain, while improving the accuracy of alive/active/engine status.

The user-visible 2-in/2-out MboxDIY device is therefore not evidence of four-channel capture. Nor does a brief CoreAudio device appearance alone prove that the original Digidesign engine completed initialisation.

## 4. Comparison with original Digidesign default mode

The exact Mavericks binary analysis already establishes the standard Mbox 2 default preference state:
- Internal clock;
- AC3 disabled;
- enabled stream interfaces 2, 4 and 5;
- interface 3 disabled;
- 2 output channels from interface 2;
- 4 input channels from interfaces 4 and 5;
- alternate setting 3 for the enabled default interfaces.

The default original-driver active paths are therefore:

| Direction | Interface | Alternate | Endpoint | Stream role |
|---|---:|---:|---:|---|
| Playback | 2 | 3 | `0x03 OUT`, with feedback `0x83 IN` | `AsyncWrite` |
| Capture pair A | 4 | 3 | `0x85 IN` | `AdaptiveRead` |
| Capture pair B | 5 | 3 | `0x86 IN` | `AdaptiveRead` |
| Disabled alternate output path | 3 | 0 | `0x04 OUT` not active in default mode | Disabled |

This is materially different from MboxDIY's two-channel capture on interface 4 alt 2 and playback on interface 2 alt 2. MboxDIY has no feedback endpoint scheduling, no interface-5 capture stream, and no original alt-3 `AsyncWrite` / `AdaptiveRead` configuration.

The endpoint addresses line up across the two profiles (`0x03`, `0x85`, `0x86`), but that does not make the profiles interchangeable. Alternate setting, endpoint synchronization attributes, feedback, packet size and transfer class all matter.

## 5. Linux source cross-check

The Linux Mbox 2 quirk corroborates the separate alt-2 stereo profile:
- interface 2 alt 2, endpoint `0x03`, stereo S24_3BE, 48 kHz;
- interface 4 alt 2, endpoint `0x85`, stereo S24_3BE, 48 kHz;
- interface 5 is ignored by that quirk;
- interface 6 is handled as MIDI, with OUT `0x02` and IN `0x81`.

Linux's `mbox2_setup_48_24_magic()` also sends a different low-level request sequence from MboxDIY's class-style `0x22/0x01` SET_CUR calls: it first issues an IN request with `0x01/0x22`, then vendor `0x81/0xA2` OUT requests for endpoints `0x85`, `0x86` and `0x03`. Do not conflate these Linux vendor requests with MboxDIY's USB Audio class SET_CUR tuple or the original Mac driver's endpoint control path.

Linux's interface-5 ignore rule documents only what that Linux driver supports; it does not contradict the original Mac driver's explicit four-input interface selection.

## 6. What to implement next

1. **Do not copy MboxDIY's alt-2 profile.** Implement the original Internal-clock alt-3 profile first, with interfaces 2, 4 and 5 active and interface 3 disabled.
2. Resolve all 12 original `kAltInfo` records field-by-field. In particular, extract the per-interface alt-3 endpoint descriptors, service class, synchronization type, packet geometry and feedback association.
3. Reconstruct the original `AsyncWrite` feedback path on interface 2 / endpoint `0x83`; do not schedule playback as fixed 48-sample packets until feedback semantics and cadence are decoded.
4. Reconstruct two independent `AdaptiveRead` capture streams on interfaces 4 and 5 / endpoints `0x85` and `0x86`, then align their sample timelines into four input channels.
5. Compare MboxDIY's class-style endpoint SET_CUR against the original driver's request implementation and GET_CUR readback. Treat each request result and actual length as mandatory checked state.
6. Keep HAL publication stable and independent, but report hardware detected, initialised, engine-ready, streaming and healthy as separate facts.
7. Keep all USB state-changing operations blocked until the ordinary ownership route is supported and a specific hardware test is separately approved.

## 7. Current confidence

**Source-established:** MboxDIY opens interfaces 2 and 4, uses alt 2, streams stereo on `0x03` and `0x85`, sends a rate request for `0x86` without activating interface 5, and statically publishes two stereo CoreAudio streams.

**Original-driver static analysis:** default Internal mode selects interfaces 2/4/5 at alt 3 for 2-out/4-in; interface 3 stays disabled.

**Still unresolved:** complete alt-3 `kAltInfo` decoding, exact packet cadence and feedback encoding, four-channel channel order, and the reason MboxDIY sends the unused `0x86` rate request.

No USB request, interface open, configuration change, reset, re-enumeration, seizure, or service termination was performed for this note.
