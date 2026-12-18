# Modern macOS USB access boundary: device requests versus audio interfaces

**Research date:** 16 December 2026  
**Target:** standard Digidesign Mbox 2 (VID 0x0dba, PID 0x3000)  
**Scope:** Apple IOUSBLib API/source review and comparison with the Eleven Rack engine design. No hardware operation performed.

## Executive conclusion

The Apple IOUSBLib source confirms three distinct layers that must not be conflated:

1. **Device session:** `IOUSBDeviceInterface::USBDeviceOpen()` opens the USB device and establishes a device-level client session.
2. **Endpoint-zero control:** `IOUSBDeviceInterface182::DeviceRequest()` sends a request through the device's default control pipe.
3. **Streaming interface access:** `IOUSBInterfaceInterface::USBInterfaceOpen()` opens a specific interface for exclusive access; isochronous pipe operations require that interface to be open.

This supports a narrow technical possibility: a user-space process may be able to send a device-recipient endpoint-zero control request without opening the audio-streaming interfaces. It does **not** establish that such a request will be allowed or harmless while Apple's `usbaudiod` owns the Mbox audio interfaces.

The key audio constraint remains: the Eleven Rack architecture obtains audio by opening its vendor-specific streaming interfaces with ordinary `USBInterfaceOpen()`. Apple's IOUSBLib documentation says isochronous reads/writes require an open interface. If `usbaudiod` has an exclusive open on Mbox interfaces 2, 4 and 5, our user-space engine cannot simply perform those transfers alongside it. We will not use seize, stop `usbaudiod`, or change the architecture to a DriverKit/dext solution under the current project decision.

## Source-level API facts

The Apple-published IOUSBFamily header documents:

- `USBDeviceOpen()` on the device interface as establishing an exclusive device session; it can return `kIOReturnExclusiveAccess` if another task already has the device open.
- `DeviceRequest()` on `IOUSBDeviceInterface182` as sending a request on the default control pipe.
- `USBInterfaceOpen()` as the interface-level open operation.
- `ReadIsochPipeAsync()` and `WriteIsochPipeAsync()` as isochronous operations that require the interface to be open.

The header keeps the device and interface method tables separate. A successful device-level open therefore cannot be treated as proof that an audio interface is open or that its isochronous endpoints are available.

Primary Apple source:
https://github.com/apple-oss-distributions/IOUSBFamily/blob/main/IOUSBFamily/Headers/IOUSBLib.h

Apple API reference:
https://developer.apple.com/documentation/iokit/iousbdeviceinterface182

## Comparison with Matt Housley's Eleven Rack explanation

Matt's 14 December 2026 response on issue #2 confirms the practical design distinction in his engine:

- It opens the USB device using ordinary `USBDeviceOpen()`.
- Apple's driver owns the Eleven Rack's USB-MIDI interface, which continues to operate independently.
- The Eleven Rack audio-streaming interfaces are vendor-specific, so Apple's USB Audio driver does not match them.
- The engine opens those audio interfaces using ordinary `USBInterfaceOpen()`; the seize path is not part of normal audio operation.

Source:
https://github.com/Matt-Housley/eleven-rack-driver/issues/2#issuecomment-7697458821

This is a strong architectural reference, but it also highlights the Mbox 2 difference: the Mbox's streaming interfaces are AudioStreaming class interfaces, and historical IORegistry evidence shows `usbaudiod` associated with interfaces 1–5, including the required audio interfaces 2, 4 and 5.

## What remains unproven

1. Whether a normal device-level open can coexist on the current M1 Pro with the current `usbaudiod` device/interface state. Historical device-open success is evidence for one prior session, not a current guarantee.
2. Whether the original Mbox `0xC0/0x85` vendor control request can safely be issued through `DeviceRequest()` while `usbaudiod` owns the audio interfaces.
3. Whether completing the original firmware/boot handshake changes the interface matching or ownership state on modern macOS.
4. Whether Apple's driver can expose working Core Audio streams after the Mbox has reached its expected initialized state.
5. Whether the current Core Audio inventory's absence of usable streams is caused by incomplete device initialization, driver matching limitations, or another issue.

No API document can answer the Mbox-specific runtime questions. They require fresh, bounded evidence from the target Mac and hardware.

## Practical decision gate

The next M1 Pro session should be divided into separate, approved gates:

**Gate A — read-only state:** capture current IORegistry ownership and the read-only Core Audio device/stream/format inventory. Preserve raw output and SHA-256 in the repository and a second archive.

**Gate B — device-level control feasibility:** only after the state is recorded and the exact request's effects/recovery are reviewed, decide whether a single explicitly approved device-recipient endpoint-zero request is justified. A device open alone is not proof of audio access. Do not turn this into a poll loop or replay the Linux reset/configuration sequence.

**Gate C — audio access:** do not attempt interface opens or isochronous transfers until the current owner of interfaces 2, 4 and 5 is positively established and a safe ordinary-open-only test is separately approved. An ordinary-open exclusive-access result is a hard stop. No seize, owner eviction, reset or configuration change.

## Project implication

The user-space route remains worth pursuing for device control and for a possible Core Audio HAL bridge, but the Eleven Rack audio-transport pattern is **not yet shown to be directly portable** while Apple's audio driver owns the Mbox streaming interfaces.

This makes the firmware/class-compliant research a meaningful contingency rather than an unrelated curiosity: a properly working device firmware could potentially let Apple's native USB Audio stack expose the Mbox's streams directly. That is a hypothesis, not a proven result; the existing firmware's descriptors, boot behaviour and macOS Core Audio exposure still need to be tested.

No firmware update, USB state-changing request, interface open, isochronous transfer, seize, `usbaudiod` eviction or DriverKit/dext work was performed.
