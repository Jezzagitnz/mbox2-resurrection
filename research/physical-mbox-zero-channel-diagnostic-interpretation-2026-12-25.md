# Physical Mbox 2 zero-channel diagnosis — 25 December 2026

## Purpose

Record the distinction between (a) the physical Mbox 2 being enumerated by macOS, (b) USB AudioStreaming interfaces being instantiated, (c) Core Audio stream objects being published, and (d) an interface being moved from its idle alternate setting to an active streaming alternate setting.

The immediate problem is not device discovery. The physical Digidesign Mbox 2 already appears in Audio MIDI Setup, but reports no valid formats and zero input/output channels.

## Confirmed observations

- The physical device is VID 0x0dba / PID 0x3000, revision 0x0138, configuration 1.
- The physical Mbox 2 appears in Audio MIDI Setup. It has not exposed usable channel counts or formats in the recorded modern-macOS observations.
- `usbaudiod` is Apple's USB audio daemon; its manual page describes it as implementing Apple's USB audio driver for devices compliant with USB-IF Audio Device Class definitions, including enumeration, streaming and control through Core Audio.
- Read-only IORegistry observations found Audio Control interface 1 and AudioStreaming interfaces 2–5 with `usbaudiod` clients attached. Those instantiated interface objects showed alternate setting 0 and zero endpoints.
- The full 646-byte configuration descriptor was separately read and parsed. It contains alternate settings 2 and 3 for the PCM paths, with isochronous endpoints. Interface 3 also has alternate setting 6, associated by legacy research with an AC-3 output path.
- The descriptor-advertised PCM paths are Type I, two-channel, 24-bit, three-byte subframes, with rates described from 8 kHz to 48 kHz.
- The Mavericks driver statically selects alternate setting 6 when AC-3 is enabled; otherwise it selects setting 2 when the opaque clock-source preference byte equals 1, or setting 3 for other values. The meaning of that clock-source byte remains unresolved.
- Linux's Mbox 2 quirk configures interface 2 alternate setting 2 for playback and interface 4 alternate setting 2 for capture at 24-bit / 48 kHz. This is a reference configuration, not proof that macOS should use the same settings.

## Important interpretation: alternate setting 0 is not itself the fault

USB Audio Class specifications use alternate setting 0 as the zero-bandwidth/idle setting for AudioStreaming interfaces. A streaming alternate setting provides the isochronous endpoint(s). Therefore seeing the instantiated interface objects at alternate setting 0 is compatible with a device that has not started streaming; it does not prove the descriptor lacks audio endpoints or that the interfaces are malformed.

The more important symptom is that Core Audio reports no stream IDs / no channels / no valid formats. That is a publication or descriptor-interpretation failure, not merely the expected idle alternate-setting state.

Do not attempt to fix this by manually selecting alternate setting 2 or 3 on interfaces 2–5 while Apple's daemon owns them. That would conflict with the project's ordinary-access/no-forced-ownership boundary and would not establish why Core Audio failed to publish streams.

## Diagnostic layers to keep separate

1. **USB device enumeration:** physical device and configuration 1 are visible. Already demonstrated.
2. **USB interface matching:** interfaces 1–5 have Apple daemon clients. Already observed.
3. **Descriptor interpretation:** determine whether Apple's USB audio stack has accepted the AudioControl topology and each AudioStreaming alternate setting/format. Not yet demonstrated by the available registry listing.
4. **Core Audio publication:** query the physical device's stream IDs, direction, stream object properties, and input/output stream-configuration channel counts. The new app and standalone read-only diagnostics target this layer.
5. **Active streaming:** alternate-setting selection, endpoint pipes and isochronous transfers. Not demonstrated and not the first diagnostic step.

## What the current evidence does and does not imply

- `AppleUSBAudioStreamPropertiesReady = Yes` on an interface is not proof that Core Audio has published a stream object or channel configuration.
- An interface object at alternate setting 0 is not proof that no active alternate settings exist in the configuration descriptor.
- A device-level 48 kHz property is not proof that a valid 48 kHz stream format has been published.
- A zero-channel Audio MIDI Setup entry does not mean the physical device failed to enumerate.
- The presence of a `usbaudiod` client does not prove that the daemon successfully parsed every class-specific descriptor or built a usable Core Audio stream.

## Revised investigation order

1. Run the read-only Core Audio diagnostic against the **physical Digidesign Mbox 2**, not the MboxDIY virtual device. Record device UID, model UID, transport, nominal rate, alive/running state, stream IDs by scope, stream direction, stream object identity/properties, and input/output buffer counts and channel totals.
2. If stream IDs are absent, focus on AudioControl/AudioStreaming descriptor acceptance and the device's startup/firmware state. Do not start by changing alternate settings.
3. If stream IDs exist but channel totals are zero, inspect each stream's direction, physical/virtual formats, available formats, active state and the device stream-configuration property.
4. If only one direction is published, compare the corresponding interface/terminal/endpoint descriptor path without assuming interface numbers map directly to channel numbers.
5. Compare the physical device's results with MboxDIY's separate virtual device only as a control for Core Audio publication. MboxDIY's published 2-in/2-out streams do not prove that its USB transport works or that the physical Apple device is healthy.
6. Only after read-only evidence narrows the failure should a separately reviewed and explicitly approved hardware test be considered.

## macOS version consideration

Apple's TN3190 states that beginning with macOS Tahoe 26, Apple no longer publishes the deprecated IOAudioFamily kernel IOServices such as AppleUSBAudioEngine, AppleUSBAudioDevice and AppleUSBAudioStream. Therefore absence of those legacy registry objects on Tahoe 26 or later must not be used as evidence that the modern Core Audio device is absent. Query Core Audio directly and correlate it with USB host services using supported properties.

## Safety boundary

This note authorises no hardware action. No USB request, interface open, alternate-setting change, endpoint transfer, reset, reconfiguration, firmware operation, or service termination was performed in this investigation. Keep SIP and normal Startup Security enabled. Do not seize interfaces or compete with Apple's USB audio service.
