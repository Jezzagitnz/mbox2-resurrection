# Static USB Audio descriptor audit — standard Mbox 2

**Date:** 19 December 2026  
**Target:** VID 0x0DBA / PID 0x3000 / bcdDevice 0x0138  
**Source:** Preserved 646-byte configuration descriptor at `research/usb/mbox2_configuration_descriptor.bin` on branch `driverkit-foundation`. SHA-256: `516938b084725728180d926929a27802d3b327c3b308d6bcb314b38fd56c4827`.  
**Method:** Offline decode of the saved descriptor. No hardware access or USB requests.

## Executive finding

The default alt-3 AudioControl/AudioStreaming graph is internally coherent on the fields decoded here. The three default PCM streams link to valid USB terminals; the Type-I format descriptors consistently advertise two-channel, 24-bit packed PCM with a continuous 8–48 kHz range; playback is asynchronous with an associated synchronization endpoint; and both capture endpoints are synchronous.

This makes a grossly broken terminal-link graph or unsupported PCM format a less likely explanation for Apple's zero-stream behaviour.

One asymmetry deserves targeted follow-up: the class-specific endpoint descriptor for playback endpoint 0x03 advertises no endpoint controls (`bmAttributes=0`), while the two capture endpoints advertise Sampling Frequency Control (`bmAttributes=1`). The original Digidesign driver nevertheless sends SET_CUR sample-rate requests to all three data endpoints. This could affect Apple's ability to configure or publish the asynchronous playback stream, but the descriptor alone does not prove that it causes the whole device to disappear.

## Default alt-3 stream graph

| Interface | AS terminal link | Terminal graph | Data endpoint | Endpoint attributes | Meaning |
|---|---:|---|---|---:|---|
| 2 | 5 | USB-streaming input terminal 5 → physical output terminal 6 | 0x03 OUT | 0x05 | Asynchronous playback |
| 4 | 2 | Physical input terminal 1 → USB-streaming output terminal 2 | 0x85 IN | 0x0D | Synchronous capture pair A |
| 5 | 4 | Physical input terminal 3 → USB-streaming output terminal 4 | 0x86 IN | 0x0D | Synchronous capture pair B |

The AudioControl header declares four streaming interfaces: 2, 3, 4 and 5. Interface 3 is a separate/alternate playback path and is not part of the original driver's default Internal-clock profile.

The AudioStreaming general descriptors for the default streams point to terminal IDs 5, 2 and 4 respectively. All those IDs resolve to descriptors in the AudioControl graph.

## PCM format declarations

The default alt-3 Format Type I descriptors on interfaces 2, 4 and 5 have the same bytes:

`0e 24 02 01 02 03 18 00 40 1f 00 80 bb 00`

Decoded:
- Format Type I;
- two channels;
- three-byte subframe;
- 24-bit resolution;
- continuous sample-rate range;
- minimum 0x001F40 = 8,000 Hz;
- maximum 0x00BB80 = 48,000 Hz.

This is packed 24-bit PCM, not 32-bit float on the USB wire.

## Synchronization descriptors

### Playback interface 2, alt 3

Data endpoint 0x03 descriptor:

`09 05 03 05 28 01 01 00 83`

- Isochronous, asynchronous data endpoint (`bmAttributes=0x05`).
- Maximum packet size 296 bytes.
- One-millisecond service interval.
- `bSynchAddress=0x83`.

Associated synchronization endpoint 0x83 descriptor:

`09 05 83 01 03 00 01 02 00`

- Isochronous endpoint with no synchronization type (`bmAttributes=0x01`).
- Three-byte payload.
- One-millisecond polling interval.
- `bRefresh=2`, meaning new synchronization feedback every (2^2=4) ms.
- `bSynchAddress=0`.

The zero upper attribute bits on this UAC1 synchronization endpoint are reserved by the UAC1 Table 4-22 definition; do not incorrectly apply the later UAC2 feedback-endpoint usage encoding to this UAC1 descriptor.

### Capture interfaces 4 and 5, alt 3

- Endpoint 0x85 IN: `bmAttributes=0x0D`, synchronous isochronous data, 296-byte maximum, one-millisecond interval.
- Endpoint 0x86 IN: same attributes and packet geometry.
- Their class-specific endpoint descriptors both advertise Sampling Frequency Control and report zero lock delay.

This matches the original driver's use of two independent AdaptiveRead services for the default four-input path.

## The endpoint-control asymmetry

Playback endpoint 0x03 is followed by class-specific endpoint descriptor:

`07 25 01 00 00 00 00`

Its `bmAttributes=0x00` advertises no endpoint-specific controls.

Capture endpoints 0x85 and 0x86 are each followed by:

`07 25 01 01 00 00 00`

Their `bmAttributes=0x01` advertises Sampling Frequency Control.

This is notable because the original Digidesign driver performs endpoint sample-rate SET_CUR operations for 0x03, 0x85 and 0x86, and reads back rates. The descriptor says the playback endpoint does not advertise the same control that the original driver uses.

Possible interpretations:
1. The descriptor bit is inaccurate/legacy firmware behaviour, and the original driver knows to issue the request anyway.
2. Apple's class driver obeys the descriptor and does not issue SET_CUR to 0x03, leaving an asynchronous playback path at an unexpected/default rate.
3. The bit is not the cause of device-level stream publication failure; the original request may be vendor-tolerated even though the class-specific descriptor does not advertise it.

The next static step is to compare this exact endpoint-control declaration with the original driver's rate-setting and GET_CUR call paths, and with Apple's documented UAC1 endpoint-control behaviour. Do not infer that changing the descriptor or sending another request is safe.

## What this audit rules down

The saved descriptor does not show an obvious defect in:
- the AudioControl collection's interface list;
- the default AS terminal links;
- the terminal IDs referenced by those links;
- the Type-I PCM format declarations;
- the default playback feedback association;
- the default capture endpoint synchronization types;
- the 296-byte full-speed endpoint capacity.

It does **not** establish that Apple's class driver accepts the full multi-stream clock model, that the hardware is in its expected operational state, or that the device publishes Core Audio streams.

## Highest-value remaining questions

1. Does Apple's ADC1 clock inference handle this combination of one asynchronous playback stream and two synchronous capture streams when all three advertise the same 8–48 kHz range?
2. Does Apple's driver require playback endpoint 0x03 to advertise Sampling Frequency Control before it will configure/publish the stream?
3. Does the original firmware need the vendor-specific boot poll before Apple's class driver can activate the standard AudioStreaming interfaces?
4. Does the current Core Audio device object expose any stream objects or available physical formats before and after the device's brief appearance?

## Safe investigation order

1. Finish the static comparison of original driver endpoint rate-control calls with the endpoint descriptors.
2. Review Apple's documented ADC1 multi-stream clock inference and class-driver diagnostics.
3. When the Mac is available, run only the already-planned read-only Core Audio inventory and capture current USB owner state. No endpoint open, configuration change, reset or control request.
4. Treat any new vendor-specific handshake as a separate hardware experiment requiring an explicit warning and approval. The earlier 0x01 response and subsequent session-identity loss remain unresolved; do not repeat a polling loop.

## References

- USB Audio Device Class 1.0, Sections 4.5–4.6 and 5.2.3: https://www.usb.org/sites/default/files/audio10.pdf
- Apple TN3190, USB audio device design considerations: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations
- Original Digidesign request analysis: `research/firmware-handshake.md` and the original Mavericks disassembly references.
