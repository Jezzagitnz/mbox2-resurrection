# Apple USB audio guidance and the no-Dext architecture boundary — 25 December 2026

## Why this matters

Apple's TN3190, "USB audio device design considerations" (first published 7 October 2025), documents current USB audio integration behavior and clarifies two constraints relevant to this project:

1. On macOS Tahoe 26 and later, the deprecated IOAudioFamily registry services `AppleUSBAudioEngine`, `AppleUSBAudioDevice` and `AppleUSBAudioStream` are no longer published. Do not use their absence as evidence that the physical device or its Core Audio device is absent. Query Core Audio directly and correlate the device to USB host services through supported mechanisms.
2. Apple states that when a custom driver is needed, a DriverKit driver extension can inhibit the built-in USB Audio class driver through standard driver matching. If an `AudioServerPlugIn` has no dext, Apple says a codeless dext must be provided and installed to inhibit the built-in USB audio driver.

Primary source: Apple TN3190:
https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations

## Consequence for this project

The project has an explicit constraint against DriverKit/dext, privileged helpers, and forced service takeover. Therefore we must not quietly assume that an independent AudioServerPlugIn can simply replace Apple's physical USB audio driver while satisfying those constraints.

Keep the architectures distinct:

### A. Recover Apple's existing physical Core Audio device (preferred)

- The physical Digidesign Mbox 2 already appears in Audio MIDI Setup, but with zero channels / no valid formats.
- Investigate why Apple's USB audio class driver has not published usable streams.
- Continue read-only Core Audio inspection first.
- Investigate descriptor acceptance, device startup/readiness and normal matching lifecycle.
- This path best respects the no-Dext and no-forced-ownership constraints if it can be made to work.

### B. Independent AudioServerPlugIn with its own USB transport (fallback, currently constrained)

- MboxDIY demonstrates that an AudioServerPlugIn can publish virtual stream objects even when its USB transport fails.
- Publishing virtual stream objects does not grant access to the physical Mbox USB streaming interfaces.
- Apple's TN3190 says a plug-in without a dext needs a codeless dext to inhibit Apple's USB audio class driver. That conflicts with the project's current no-Dext constraint.
- A separate plug-in may still be useful as a diagnostic or architecture prototype, but it must not be represented as a proven production path for the physical hardware under the current constraints.
- Do not introduce a codeless dext, DriverKit target, or installation requirement without the user explicitly changing the project constraints.

## Device identity and Tahoe 26

TN3190 documents the USB Core Audio device UID layout:

`AppleUSBAudioEngine:<manufacturer>:<device>:<serial-or-location>:N[,M]`

The trailing interface number(s) identify the streaming interface(s) associated with that published device. This is useful when present on supported OS versions, but should not be hard-coded as the only correlation method because the deprecated IOAudioFamily registry services are no longer published on Tahoe 26 and later.

The app's read-only diagnostic should therefore capture the physical Core Audio device UID, model UID, transport type, nominal sample rate, alive/running state, stream IDs by scope, stream directions, and channel configuration. The standalone C++ inventory already reports most of these fields. The Swift Debug panel should be brought into parity where practical.

## Revised priority

1. Physical device Core Audio stream-publication diagnosis.
2. Original startup/readiness and normal USB service-matching research.
3. Determine whether an existing supported Apple class-driver path can be restored without taking streaming interface ownership.
4. Keep the independent HAL/USB-engine design as a constrained fallback; revisit only if the user changes the no-Dext constraint or a supported non-conflicting integration is demonstrated.

## Safety / scope

No hardware was accessed. No USB requests, interface opens, alternate-setting changes, service termination, reset, firmware operation, DriverKit installation, or codeless dext changes were performed.
