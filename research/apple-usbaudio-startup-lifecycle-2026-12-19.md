# Apple USB Audio startup lifecycle and what a transient Mbox 2 device means

**Date:** 19 December 2026  
**Purpose:** Interpret the reported brief CoreAudio appearance without assuming the failure stage.

## Public source examined

The public AppleUSBAudio 273.4.1 source mirror exposes the legacy USB Audio class driver's startup sequence in `AppleUSBAudioDevice.cpp`. It is historical source and must not be treated as a complete description of the current macOS Tahoe 26 implementation, but it is useful evidence for the older AppleUSBAudio architecture.

The observed sequence is:

1. `AppleUSBAudioDevice::start(provider)` casts its provider to the USB control interface and opens that interface.
2. It allocates an asynchronous init thread and calls `super::start(provider)`, which schedules `initHardware`.
3. `initHardware` dispatches `protectedInitHardware` through the command gate.
4. `protectedInitHardware` builds a configuration dictionary from the USB configuration descriptor.
5. It requires AudioStreaming interfaces, builds the AudioControl connection graph, and requires a non-empty graph.
6. It obtains the streams controlled by that AudioControl interface and requires at least one stream.
7. It creates audio engines, activates them, and calls the superclass hardware initialisation.
8. Only after the subsequent initialisation work does it call `IOService::registerService(kIOServiceAsynchronous)`.

The source therefore distinguishes “USB device/interface is present” from “Apple's USB Audio service has successfully built and registered its audio device.”

## What this says about the Mbox 2 symptom

The user reported that the original Mbox 2 briefly appears in Audio MIDI Setup alongside MboxDIY, then disappears. If that observation corresponds to a genuine CoreAudio device-added event, it is evidence that Apple's driver progressed beyond simple USB enumeration and reached at least a temporary publication stage. It would make a pure descriptor-discovery failure less likely than a later device/session loss or driver teardown.

This remains conditional. Audio MIDI Setup's visual update is not a timestamped CoreAudio event, and the 273.4.1 source is not the current Tahoe implementation. The passive lifecycle observer is still needed to determine whether:
- the USB device/interface services terminate;
- the USB services remain stable while CoreAudio removes the device;
- a CoreAudio device is added with zero streams/channels and then removed;
- a stream/channel property change occurs before removal.

## Implication for the handshake experiment

The original Digidesign sequence sets configuration, rematches interfaces 0 and 6, performs its one-byte handshake, and then creates the Ray audio engines. Apple's class driver instead performs its own descriptor/graph/stream construction and does not know that Mbox-specific handshake.

The interface-6 vendor-request probe can test whether the original one-byte request is accepted without taking ownership of interfaces 2/4/5. However, if the class driver has already completed its one-time hardware initialisation and published a CoreAudio device before the vendor request is sent, a successful request afterwards may not cause the class driver to rebuild its audio engines. The test must therefore correlate the request with the CoreAudio/USB event timeline; it cannot assume a post-publication request triggers a retry.

The probe is deliberately manual-only. No automatic retry, service rematch, device reset, or re-enumeration has been added.

## macOS Tahoe 26 caveat

Apple TN3190 says that macOS Tahoe 26 no longer publishes the legacy IOAudioFamily-based `AppleUSBAudioEngine`, `AppleUSBAudioDevice`, and `AppleUSBAudioStream` IORegistry services. CoreAudio still uses the USB Audio UID naming convention, but the old IORegistry objects are no longer a dependable diagnostic surface. The project's lifecycle observer therefore reads the CoreAudio device/stream properties directly and tracks USB device/interface registry services separately.

## Sources

- AppleUSBAudio 273.4.1 source mirror, `AppleUSBAudioDevice.cpp`: [start and protectedInitHardware](https://github.com/nickdowell/AppleUSBAudio-273.4.1/blob/master/AppleUSBAudioDevice.cpp).
- Apple TN3190: [USB audio device design considerations](https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations).
