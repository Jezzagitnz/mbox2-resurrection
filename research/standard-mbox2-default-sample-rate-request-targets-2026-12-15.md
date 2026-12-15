# Original Mbox 2 default sample-rate request target set — 15 December 2026

## Executive finding

For the standard Mbox 2 default (Internal clock, AC3 off, alt 3), the original driver sends endpoint sample-rate `SET_CUR` to all three active audio data endpoints:

- interface 2 OUT endpoint `0x03` — playback data;
- interface 4 IN endpoint `0x85` — first capture stream;
- interface 5 IN endpoint `0x86` — second capture stream.

The interface 2 feedback endpoint `0x83` is **not** a sample-rate `SET_CUR` target. The AsyncWrite wrapper passes the external sample-rate information to its feedback helper separately.

## Exact call chain

1. `RayEngine::CommonConfigureSteps()` calls `RayEngine::SetSampleRate()` through vtable slot `+0xc50`.
2. `RayEngine::SetSampleRate()` at `0xc038` iterates the engine's active `MaudioShDrRayUsbStream` objects.
3. For each active stream, it calls `MaudioShDrRayUsbStream::SetSampleRate()` at `0x8cf6`.
4. The stream method iterates its `MaudioShDrRayUsbInterfaceService` collection, filters with `IsActive()`, and calls service `SetSampleRate()`.
5. `MaudioShDrRayUsbInterfaceService::SetSampleRate()` at `0x4342` delegates to the current interface wrapper's virtual `SetSampleRate()` at slot `+0x8d8`.
6. The interface wrapper's base `SetSampleRate()` reads the endpoint descriptor from its active data pipe at `this+0xc0`, takes `bEndpointAddress`, and builds the synchronous endpoint request:
   - `bmRequestType=0x22`
   - `bRequest=0x01`
   - `wValue=0x0100`
   - `wIndex=bEndpointAddress`
   - `wLength=3`
   - 48 kHz payload `80 BB 00`.

## Default per-interface dispatch

| Interface | Default subclass | Data pipe | Sample-rate SET_CUR target | Other role |
|---:|---|---|---|---|
| 2 | AsyncWrite | OUT data pipe | `0x03` | Separate feedback pipe `0x83`; AsyncWrite::SetSampleRate passes external-rate information to its feedback helper |
| 4 | AdaptiveRead | IN data pipe | `0x85` | Capture |
| 5 | AdaptiveRead | IN data pipe | `0x86` | Capture |
| 3 | Disabled in default mode | None active | None | Alternate output path |

The AsyncWrite subclass method at `0xe126` calls `AsyncFeedback::SetExternalSampleRate()` using its feedback object at `this+0x220`, then dispatches to the base data-pipe `SetSampleRate()`. The feedback endpoint is therefore used for feedback timing/state, not as a fourth sample-rate request target.

## Primary interface for external sample-rate changes

`RayEngine::SetPrimaryInterfaceForExternalSampleRateChanges()` at `0xbf54` iterates stream interfaces in the original table order and marks the first active service that is either AsyncWrite or AdaptiveRead. With the standard default mask, interface 2 is encountered first and is marked as the primary service. This is the AsyncWrite path with feedback endpoint `0x83`.

This primary designation is separate from the ordinary initial `SET_CUR` dispatch, which reaches all three active data pipes.

## Boot sequence consequence

The confirmed default engine configuration is now:

1. All four stream interfaces to alt 0.
2. Alt 3 on enabled interfaces 2, 4 and 5; interface 3 remains alt 0.
3. Obtain/retain the active data and feedback pipes.
4. Send 48 kHz endpoint `SET_CUR` to `0x03`, `0x85`, and `0x86`.
5. Apply stream formats and finalise buffers.
6. Create controls, complete the IOAudioEngine configuration transaction, resume and register the engine.
7. Actual isochronous streaming starts later through `StartStreams()`.

This closes the sample-rate target question for the standard default mode. The AC3 alt-6 inconsistency and the physical LED trigger remain unresolved.

## Safety

Static-only analysis. No USB request, alternate-setting change, reset, re-enumeration, interface seizure, `usbaudiod` change, or hardware test was performed or authorised.
