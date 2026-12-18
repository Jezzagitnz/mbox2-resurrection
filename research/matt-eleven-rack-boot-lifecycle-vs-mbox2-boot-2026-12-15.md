# Matt Eleven Rack boot lifecycle versus Mbox 2 boot sequence — 15 December 2026

## Executive answer

Matt Housley's repository gives us a concrete, working **Eleven Rack user-space engine startup and streaming lifecycle**. It does not give us the Mbox 2's device-specific boot protocol, nor does it prove that the Mbox 2 can be started on modern macOS under the project's no-seize/no-dext constraints.

The distinction is important:

1. **Host/engine lifecycle:** how a user-space process finds a USB device, obtains USB interfaces, configures streams, submits isochronous transfers, shares audio with Core Audio, and tears down cleanly. Matt's code is an excellent reference for this.
2. **Device-specific startup protocol:** which requests, configuration values, interfaces, alternate settings, clocks, sample rates and firmware handshakes a particular device needs. Matt's code documents Eleven Rack behavior only.
3. **Mbox 2 modern ownership/deployment:** whether the process can obtain ordinary exclusive opens of Mbox 2 interfaces 2, 4 and 5 while macOS's USB audio service has historically owned them. Matt's implementation does not resolve this Mbox-specific blocker.

## Matt's current engine startup, as found in source

Reviewed public upstream files on 15 December 2026:
- `ElevenRackBridge/erengine.c`
- `ElevenRackBridge/erprobe.c`
- `ElevenRackBridge/erstream.c`
- `History.txt`

Primary source links:
- https://github.com/Matt-Housley/eleven-rack-driver/blob/main/ElevenRackBridge/erengine.c
- https://github.com/Matt-Housley/eleven-rack-driver/blob/main/ElevenRackBridge/erprobe.c
- https://github.com/Matt-Housley/eleven-rack-driver/blob/main/ElevenRackBridge/erstream.c
- https://github.com/Matt-Housley/eleven-rack-driver/blob/main/History.txt

The normal `erengine` startup path in the current source does the following:

1. Match the Eleven Rack by VID/PID and obtain an `IOUSBDeviceInterface500`.
2. Call ordinary `USBDeviceOpen()`. The source then contains a `USBDeviceOpenSeize()` fallback if the ordinary device-level open returns `kIOReturnExclusiveAccess`.
3. Call `SetConfiguration(1)`.
4. Set the Eleven Rack clock source with a device-level USB Audio Class `SET_CUR` request (`bmRequestType=0x21`, `bRequest=0x01`, `wValue=0x0100`, `wIndex=0x8001`, one-byte source).
5. Obtain the rate persisted by Core Audio (bounded query, with a default fallback) and set the hardware sample rate with another device-level `SET_CUR` (`wIndex=0x8101`, four-byte rate). It then performs a rate readback.
6. Find the two Eleven Rack audio interfaces: interface 4 capture and interface 3 playback.
7. Open those interfaces with ordinary `USBInterfaceOpen()` and select the engine's active alternate setting.
8. Discover the isochronous pipes from the selected alternate descriptors.
9. Create interface async event sources and add them to the engine run loop.
10. Allocate request buffers, obtain the USB bus frame number, schedule a lead frame, and arm the asynchronous isochronous IN/OUT request pools.
11. Create/attach the shared-memory ring for the Core Audio plug-in, publish engine-running and sample-rate state, then run the event loop.
12. On shutdown, stop transfers through the completion/stop path, return both interfaces to alternate 0, close the interfaces, close the device and release the objects.

The source also has a later rate-change path: drain outstanding transfers, move interfaces to alt 0, issue the new sample-rate request, restore the streaming alternate, reset scheduling state and re-arm the request pools.

This is a useful complete example of the host-side USB streaming lifecycle. It is not a universal USB-audio boot recipe.

## Important source nuance: Matt's seize fallback

Matt's current `erengine.c` does contain a device-level `USBDeviceOpenSeize()` fallback immediately after ordinary `USBDeviceOpen()`. His issue reply explains that this is not the normal audio-interface path and is believed to address stale device-level ownership.

The audio interfaces themselves are opened with ordinary `USBInterfaceOpen()`; no interface-level seize fallback appears in the normal engine startup excerpt.

For Mbox 2, the project rule remains stricter:
- do not port the device-level seize fallback;
- do not use interface seize;
- do not evict `usbaudiod`;
- do not reset/re-enumerate to dislodge ownership.

The fact that Matt's engine can use a device-level fallback does not make it appropriate for Mbox 2.

## What Matt's code does not show

The inspected Eleven Rack engine startup does not perform an Mbox-like vendor firmware handshake. Its device setup is based on the Eleven Rack's own UAC2 clock-source and sample-rate controls, its own configuration and interface numbers, and its own high-speed isochronous endpoint profile.

The Eleven Rack source uses:
- interface 3 for playback;
- interface 4 for capture;
- high-speed isochronous scheduling;
- a device-level clock-source request and UAC2 sample-rate control.

The standard Mbox 2 default path established from its original Mavericks driver instead uses:
- interface 2 for playback;
- interfaces 4 and 5 for capture;
- full-speed USB scheduling;
- the Mbox 2's own one-byte device-level request `0xC0/0x85` polling routine before engine creation;
- alternate setting 3 by default (Internal clock, AC3 off);
- endpoint-level sample-rate `SET_CUR` requests to data endpoints `0x03`, `0x85` and `0x86`.

These device-specific differences mean we must not copy Matt's interface numbers, clock requests, rate-request recipient/index, alternate setting, packet cadence or transfer scheduling into the Mbox driver.

## What is already known from the original Mbox 2 driver

The Mbox 2-specific startup path is not missing wholesale. Static analysis of the original Mavericks binary has already established:

1. `UsbSetConfiguration(1,false)`.
2. Rematch/register interface 0.
3. Rematch/register interface 6.
4. Run the bounded one-byte firmware polling routine (`0xC0/0x85`, `wValue=1`, `wIndex=1`, one byte). A returned byte `0x01` is the retry condition, not acceptance; the helper returns void and does not itself determine the `initHardware()` Boolean result.
5. Create the audio engine and its interface service objects.
6. Configure all stream interfaces at alt 0, then apply alt 3 to enabled interfaces 2, 4 and 5.
7. Set the sample rate on data endpoints 0x03, 0x85 and 0x86; apply formats and finalise buffers.
8. Register the engine.
9. Later, when Core Audio starts IO, schedule the low-latency isochronous stream transfers.

This is a much more device-specific reconstruction than the Eleven Rack source can provide. It is based on the original Mbox driver rather than inference from a different interface.

## The unresolved blocker remains ownership, not lack of a generic boot recipe

The historical Mbox 2 IORegistry capture (19 November 2026) showed `UsbExclusiveOwner = "pid 84971, usbaudiod"` on interfaces 1–5. The standard Mbox audio engine needs interfaces 2, 4 and 5.

Matt's successful ordinary interface opens do not establish that Mbox 2 can do the same, because his audio interfaces are vendor-specific and are not claimed by Apple's USB Audio class driver. Mbox 2's required audio interfaces were historically owned by `usbaudiod`.

The safe next check remains a read-only refresh of `UsbExclusiveOwner` on interfaces 2, 4 and 5 when the Mac is available. If `usbaudiod` is still the owner of any required interface, stop. No open test, seize, service termination, device capture, reset or re-enumeration is authorised as a workaround.

## Implementation conclusion

Matt supplies the reusable engine skeleton and a proven Core Audio/shared-memory/isochronous architecture. The Mbox 2 original binary supplies the device-specific startup recipe. The Mbox project must combine those two sources carefully, preserving the Mbox-specific requests and full-speed stream behavior while refusing any ownership workaround that violates the agreed constraints.

This note is a source comparison and research record only. No upstream Matt code was copied, no USB operation was performed, and no Mbox hardware was accessed.
