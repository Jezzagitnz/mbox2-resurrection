# Mbox 2 class-driver match and Apple Core Audio fallback — 15 December 2026

## Executive finding

The historical descriptor analysis classifies the standard Mbox 2 as a composite USB Audio device:

| Interface | Descriptor role |
|---|---|
| 0 | DFU-related class/subclass; exact operational role unresolved |
| 1 | Audio Control |
| 2 | Audio Streaming |
| 3 | Audio Streaming |
| 4 | Audio Streaming |
| 5 | Audio Streaming |
| 6 | Vendor-specific / MIDI-related |

This matters because the interfaces that the original Digidesign engine needs are not vendor-specific exceptions like the Eleven Rack's audio interfaces. They are standard AudioStreaming interfaces. The 19 November modern IORegistry/open test recorded Apple's `usbaudiod` as exclusive owner of interfaces 1–5, and ordinary interface opens of 2/4/5 returned `kIOReturnExclusiveAccess`. Interface 6, by contrast, was opened and released normally.

The most likely explanation is Apple's USB Audio class driver matching the Mbox's standard AudioControl/AudioStreaming function. The exact matching decision should still be verified from current registry properties on the Mac; the interface-class table and historical owner evidence strongly support it.

## Why this is different from the Eleven Rack

Matt's Eleven Rack audio interfaces are vendor-specific and are not claimed by Apple's USB Audio class driver. Mbox 2 interfaces 2–5 are explicitly described as AudioStreaming, with interface 1 AudioControl. The Eleven Rack's ordinary interface-open success therefore cannot be assumed to transfer to Mbox 2.

This also explains why the ownership conflict is not a stale instance of our own engine: the recorded owner was `usbaudiod`, not an orphaned Mbox process.

## Apple-supported class-driver controls

Apple TN3190 documents `InhibitAudioClassDriver` as a property merged onto the USB device service. It prevents Apple's USB Audio class driver from loading/providing audio services. TN3190 explicitly says that an AudioServerPlugIn with no driver extension must provide and install a codeless dext to set this property.

This is not a runtime cooperative release operation. It changes driver matching and prevents Apple's class driver from providing the audio services. It is therefore outside the project's chosen no-dext/no-DriverKit architecture and is not proposed.

References:
- Apple TN3190: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations
- Apple IOUSBHost matching properties: https://developer.apple.com/documentation/iousbhost/iousbhostmatchingpropertykey/interfaceclass
- Apple IOUSBLib ordinary interface-open semantics: https://github.com/apple-oss-distributions/IOUSBFamily/blob/main/IOUSBFamily/Headers/IOUSBLib.h

## A separate avenue: can Core Audio use Apple's existing device?

There is one non-ownership avenue worth checking before calling the design fully blocked: if macOS publishes usable Core Audio input/output streams for the Mbox 2 through its own USB Audio driver, the project might be able to consume those streams through public Core Audio device APIs rather than opening USB interfaces itself.

Apple documents Core Audio device objects as the basic unit of audio I/O, with stream objects representing the device's input/output streams. A client can query a device's stream list and use the normal device I/O APIs. This would not require our process to open interfaces 2/4/5.

However, this route has a hard prerequisite: the Mbox must actually expose usable input/output streams in Core Audio. The user's observed Audio MIDI Setup state is that the Mbox appears but has no active channels. That observation suggests this fallback may not be available, but it is not a substitute for a read-only query of the Core Audio object model. We should inspect:
- whether the Mbox has a Core Audio AudioDevice object;
- its input and output stream counts;
- each stream's direction and channel count;
- nominal and available sample rates;
- whether the device reports an IOProc-capable stream configuration.

Apple's current Core Audio documentation identifies `AudioHardwareDevice.streams` as the device's IO stream list:
https://developer.apple.com/documentation/coreaudio/audiohardwaredevice/streams

Apple's AudioServerPlugIn documentation describes a custom plug-in as a driver for a virtual device; it does not grant access to another device's USB interfaces:
https://developer.apple.com/documentation/coreaudio/creating-an-audio-server-driver-plug-in

This fallback can be tested with read-only Core Audio property queries when the Mac is available. It must not attempt to start IO, change sample rate, set formats, or send USB traffic until separately reviewed and approved.

## Decision and next steps

1. Keep the existing USB user-space engine architecture as the intended path, but mark direct access to audio interfaces 2/4/5 as blocked if the current `usbaudiod` owner persists.
2. When the Mac is available, perform a read-only Core Audio inventory of the Mbox device's streams and channel counts. This is a separate check from USB interface ownership.
3. If Apple exposes no usable input/output streams, the Apple-stack fallback is closed.
4. If Apple exposes usable streams, assess whether they can deliver the required channels and formats through documented Core Audio client APIs. Do not assume that a visible device with zero channels is usable.
5. Do not install a codeless dext, DriverKit extension, kext, or change SIP/Startup Security to make class-driver inhibition possible.
6. Do not seize interfaces, stop `usbaudiod`, reset/re-enumerate the device, or send further USB requests.

## Evidence boundary

- Interface role classifications come from the project's saved full 646-byte configuration-descriptor analysis.
- Exclusive ownership and the ordinary-open failure are historical observations from 19 November; current ownership must be refreshed read-only.
- The user's Audio MIDI Setup observation (device visible, no active channels) is historical user-reported state; current Core Audio stream properties still need a read-only query.
- No new hardware operation, USB request, interface open, Core Audio IO start, or system change was performed for this note.

## Conclusion

The standard Mbox 2's class-compliant audio interfaces explain why Matt's Eleven Rack ownership model does not directly apply. Apple's documented class-driver inhibition route requires a dext, which remains excluded. The only remaining non-invasive avenue worth checking is whether Apple's already-published Core Audio device exposes any real streams that a normal Core Audio client could use. If it exposes none, there is no currently documented way to obtain the required USB interfaces cooperatively under the agreed constraints.
