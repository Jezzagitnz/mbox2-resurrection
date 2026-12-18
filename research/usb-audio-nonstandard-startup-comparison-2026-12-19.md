# Comparison cases: USB audio devices with non-standard startup or control paths

**Date:** 19 December 2026  
**Purpose:** Compare real USB audio devices that need more than a generic class-driver path, and identify which lessons are relevant to the standard Digidesign Mbox 2. Static research only; no Mbox 2 hardware operations.

## Executive conclusion

“Non-class-compliant USB audio” is not one problem. The examples below fall into three different categories:

1. A device starts in a firmware-loader mode and must receive firmware before it re-enumerates as an audio device.
2. A device exposes vendor-specific USB interfaces for audio and requires a complete custom audio driver.
3. A device exposes standard USB Audio streams but also relies on vendor-specific controls for clock/sample-rate or device state.

The standard Mbox 2 appears closest to category 3, with an additional unresolved device-readiness handshake. Its saved descriptors are standard UAC1 audio descriptors, but the original Digidesign startup path performs a device-specific handshake before creating the audio engines. Apple's generic USB Audio driver does not know that Mbox-specific sequence.

## Case 1 — M-Audio Transit: firmware-loader mode followed by re-enumeration

Project: https://github.com/iRonJ/MAudioTransitAppleSi  
Background: https://ironj.github.io/maudio-transit/

The Transit begins as a DFU loader device (VID/PID 0763:2806) and becomes an audio device (0763:2006) after firmware download. The published macOS loader:
- matches both legacy IOUSBDevice and modern IOUSBHostDevice services;
- opens the device;
- finds the DFU interface and reads its functional descriptor;
- downloads firmware in DFU blocks;
- finalises the transfer and explicitly invokes USBDeviceReEnumerate;
- waits for the new audio PID to appear.

This is a genuine firmware-download/re-enumeration lifecycle. It is **not** a direct Mbox 2 recipe:
- the Mbox 2's preserved 646-byte configuration is an AudioControl/AudioStreaming configuration, not a DFU interface configuration;
- the original Mbox 2 disassembly shows a vendor-specific readiness handshake, not a documented DFU download sequence;
- no firmware upload, reset or re-enumeration operation should be inferred or attempted from the Transit example.

What is relevant: a brief CoreAudio appearance cannot by itself distinguish successful initialisation from a USB identity/session transition. The USB service identity and arrival/removal timeline must be recorded alongside CoreAudio.

## Case 2 — Roland QUAD-CAPTURE: vendor-specific audio interfaces with a custom user-space driver

Project: https://github.com/louistissot/quad-capture-macos-silicon-driver  
Protocol notes: https://github.com/louistissot/quad-capture-macos-silicon-driver/blob/main/docs/PROTOCOL.md  
Manufacturer support: https://www.roland.com/nz/support/by_product/quad-capture/

The QUAD-CAPTURE uses vendor-specific interface class codes, so macOS does not recognise it as a standard USB Audio device. Its open-source replacement uses:
- a Core Audio AudioServerPlugIn to publish the device;
- IOUSBHost isochronous transfers in user space;
- vendor-specific sample-rate control because the audio endpoints do not advertise Sampling Frequency Control;
- capture-derived implicit feedback to schedule playback;
- a device status channel and careful stream start/stop ordering.

The project documents a particularly useful lesson: the hardware can stop responding if the host stops one direction incorrectly or sends an invalid empty playback packet. Its author therefore models device lifecycle and transfer completion carefully.

This is not evidence that AppleUSBAudio can drive the Mbox 2. It is evidence that the Mbox 2's original custom engine may contain important device-lifecycle duties beyond describing the USB endpoint formats.

It also shows the architectural cost of the fallback route: a custom AudioServerPlugIn plus direct USB engine. Under the current Mbox 2 constraints, that path remains blocked if Apple's service owns the required interfaces exclusively. The QUAD-CAPTURE project's ordinary IOUSBHost access does not bypass another driver's ownership.

## Case 3 — MOTU 16A: class-compliant audio with a separate control application

Manufacturer manual: https://cdn-data.motu.com/manuals/pro-audio-v2/16A_User_Guide.pdf

The MOTU 16A documentation describes class-compliant operation using macOS's USB Audio driver on macOS 12, while CueMix Pro manages the interface's additional mixing and routing capabilities.

This is a useful example of separating:
- the standard audio transport that macOS can expose;
- the manufacturer's control plane for advanced hardware features.

It is a modern UAC device and not a close protocol match for the full-speed UAC1 Mbox 2. Its relevance is architectural: a vendor control plane can coexist with a native class-driver audio plane.

## What these comparisons imply for Mbox 2

The original Digidesign startup trace is now the most important clue:

1. Set configuration 1 using the original USB lifecycle wrapper.
2. Rematch interfaces 0 and 6.
3. Run the Mbox-specific one-byte vendor handshake (0xC0 / 0x85, wIndex=1, wLength=1).
4. Only then create the original audio engines and their stream services.

The Linux Mbox quirk uses a related request type/code but a different status request shape (wIndex=0, 18 bytes), followed by its own configuration/sample-rate setup. These exchanges must remain distinct.

The generic Apple USB Audio source examined separately:
- parses the UAC1 descriptor graph;
- publishes supported PCM formats including packed 24-bit and continuous sample-rate ranges;
- configures endpoints according to the class-specific endpoint-control bits;
- does not contain the Mbox-specific readiness handshake.

**Working hypothesis:** the Mbox's UAC1 descriptors are sufficiently conventional for Apple's parser, but the hardware may need the original device-specific readiness step before the audio streams can be activated reliably. The hypothesis is consistent with the original driver sequence, but it is not yet proven by a live event trace.

## Next diagnostic, without changing device state

The next tool should correlate, on one monotonic timeline:
- IOUSBHostDevice / IOUSBHostInterface first-match and termination events;
- USB registry identity: VID, PID, bcdDevice, location ID, USB address and service registry-entry ID;
- CoreAudio device-list add/remove events;
- CoreAudio device name, UID, alive state, input/output stream counts and channel counts;
- CoreAudio stream-property changes after the device first appears.

The monitor must not:
- open or seize the USB device or any interface;
- send vendor or class USB requests;
- set configuration or alternate settings;
- reset or re-enumerate the device;
- stop or signal usbaudiod.

This should distinguish a true USB service removal/re-enumeration from an audio-driver-only device removal. It is the safest way to decide whether the next investigation belongs in USB startup/readiness or in Apple's class-driver stream construction.

## References

- Apple USB Audio 273.4.1 source comparison: research/apple-usbaudio-273.4.1-mbox2-comparison-2026-12-19.md
- Mbox 2 original startup and handshake disassembly: research/firmware-handshake.md
- Mbox 2 Milestone 1 runtime note: research/milestone-1-usb-startup-2026-12-07.md
- Mbox 2 saved UAC1 descriptor audit: research/static-uac1-descriptor-audit-2026-12-19.md
