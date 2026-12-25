# Core Audio stream-publication diagnostic semantics — 25 December 2026

This note records the property semantics used by the read-only companion-app and standalone inventory diagnostics.

## Stream direction

The Core Audio `AudioStream` property contract defines `kAudioStreamPropertyDirection` as a `UInt32`:
- `0` = output stream
- `1` = input stream

The mapping is documented in Apple's AudioHardwareBase header reference and current Core Audio stream API:

- https://github.com/phracker/MacOSX-SDKs/blob/master/MacOSX11.3.sdk/System/Library/Frameworks/CoreAudio.framework/Versions/A/Headers/AudioHardwareBase.h
- https://developer.apple.com/documentation/coreaudio/audiohardwarestream

## Owned-object filtering

`kAudioObjectPropertyOwnedObjects` returns AudioObjectIDs owned by the queried object. Its qualifier is an array of `AudioClassID` values; the returned list is filtered to objects whose class matches one of those IDs or a subclass. Passing one `kAudioStreamClassID` as a one-element qualifier is therefore the correct way to ask for owned stream objects.

References:
- https://github.com/phracker/MacOSX-SDKs/blob/master/MacOSX11.3.sdk/System/Library/Frameworks/CoreAudio.framework/Versions/A/Headers/AudioHardwareBase.h
- https://docs.rs/coreaudio/latest/coreaudio/property/constant.OBJECT_OWNED_OBJECTS.html

## Why both stream IDs and channel configuration are queried

The diagnostic intentionally queries two different layers:

1. `kAudioDevicePropertyStreams` by global, input and output scope: identifies the AudioStream objects exposed by the device.
2. `kAudioDevicePropertyStreamConfiguration` by input and output scope: returns an AudioBufferList describing the device's channel buffers.

These are not interchangeable. A device may enumerate while returning no stream objects, or stream objects may exist while the device's channel configuration is empty or inconsistent. The physical Digidesign Mbox 2 is already known to enumerate in Audio MIDI Setup with zero channels; the new diagnostic aims to identify which of these layers is missing.

The companion-app diagnostic now reports stream IDs, stream direction, and buffer/channel counts. The standalone C++ diagnostic additionally reports owned stream objects, stream identity, active state, physical/virtual formats and available formats.

## Read-only boundary

The diagnostic uses `AudioObjectGetPropertyDataSize` and `AudioObjectGetPropertyData` only. It does not call `AudioObjectSetPropertyData`, create/start an IOProc, start/stop a device, or access USB. Apple documents the getter as returning property data into a caller-provided buffer and the setter as the separate operation that changes a property.

- https://developer.apple.com/documentation/coreaudio/audioobjectgetpropertydata
- https://developer.apple.com/documentation/coreaudio/audioobjectsetpropertydata

## Interpretation guide

| Result | Meaning to investigate |
|---|---|
| Physical device found; zero input/output stream IDs; zero channels | Physical USB-audio stack has not published stream objects/channel topology. |
| Stream IDs exist; channel count zero | Stream objects exist, but device stream configuration is absent or inconsistent. |
| Stream IDs exist in only one scope | Partial direction publication; correlate with interface/alternate-setting topology. |
| Stream IDs and channel counts exist, but no usable format | Inspect physical/virtual ASBD and available-format properties. |
| Physical device remains empty while MboxDIY virtual device reports 2-in/2-out | Confirms virtual HAL stream publication works independently of successful physical USB transport; does not identify why Apple's physical device is empty. |

The last case is particularly important: MboxDIY's virtual AudioServerPlugIn can be used as a control for stream-object publication, but it is not evidence that the physical USB interfaces are available to our user-space process.

## Current implementation status

- Standalone C++ inventory: compiled successfully on GitHub Actions macOS runner at commit `d979b8a2ea539d868efed2e0ba58d18a2d7bd8b5`.
- Companion app: stream IDs, directions, and input/output buffer-channel counts are included in the temporary Debug panel and Copy All Diagnostics (latest UI commit `52ee512894b016d19a2d19753c2998af32e4fbfc`; model implementation commit `6b0e25a7fff403bf106ad6ec910b874c44625d31`). The macOS Swift parse/type-check workflow has been triggered and is awaiting a runner.
- Hardware: not accessed; this diagnostic still needs to be run on the MacBook with the physical Mbox 2 connected and, if installed, MboxDIY present.
