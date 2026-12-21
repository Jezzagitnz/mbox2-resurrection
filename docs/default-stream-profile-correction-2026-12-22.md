# Default Mbox 2 stream-profile correction — 22 December 2026

## Change

The companion app's Swift topology model previously treated interfaces 2 and 3 as simultaneously active playback interfaces. That was an obsolete interpretation of the original driver's complete stream-interface table.

The original Mavericks driver's default Internal-clock profile uses interface mask `0x34`, enabling interfaces 2, 4 and 5:

- Interface 2, alternate 3: stereo playback, `AsyncWrite`, packed signed 24-bit big-endian, data endpoint `0x03 OUT`.
- Interface 2 endpoint `0x83 IN`: separate three-byte explicit-feedback endpoint; not an audio channel.
- Interface 4, alternate 3: stereo capture, `AdaptiveRead`, endpoint `0x85 IN`, analogue inputs 1–2.
- Interface 5, alternate 3: stereo capture, `AdaptiveRead`, endpoint `0x86 IN`, S/PDIF inputs 3–4.
- Interface 3 remains in the original driver's stream-interface table but is disabled in this default profile. Its alternate output/AC3 path is not part of the initial engine target.
- Interface 6 is not an audio stream interface.

The corrected Swift model now distinguishes all known stream interfaces from the subset enabled in the default profile. It also records the default alternate settings, transfer implementation labels, endpoint roles, wire PCM representation and evidenced sample rates.

## Implementation boundary

This is a hardware-independent model correction. It does not open an interface, change an alternate setting, send a USB request, start an isochronous transfer, or claim the device is operational.

The existing C++ protocol layer already contains the richer descriptor-derived profile. The Swift model and regression test now agree with that profile so the companion app cannot accidentally treat interface 3 as a second default playback stream or endpoint 0x83 as audio data.

## Next engine gates

1. Resolve ordinary ownership of the default audio interfaces without seize/capture or terminating Apple services.
2. Implement and validate the original default-alt-3 transfer schedule: asynchronous playback with explicit feedback, plus two adaptive stereo capture paths.
3. Validate the shared packed-S24 capture timeline and playback scheduling under real USB frame cadence.
4. Integrate the engine with a CoreAudio AudioServerPlugIn over a separately validated, bounded transport.
5. Verify four-channel 24-bit capture and two-channel playback on hardware before reporting active streams.

No hardware test was run for this change.
