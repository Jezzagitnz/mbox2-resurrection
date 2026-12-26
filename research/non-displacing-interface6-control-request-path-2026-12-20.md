# Non-displacing USB control path through the free Mbox 2 interface

Date: 2026-12-20

## Finding

Apple's modern `IOUSBHost` framework exposes a control-endpoint request API on `IOUSBHostInterface`, not only on `IOUSBHostDevice`.

- `IOUSBHostInterface` inherits from `IOUSBHostObject`.
- Apple documents `IOUSBHostObject.sendDeviceRequest(...)` as sending a request on the device's default control endpoint (endpoint zero).
- Apple also documents `IOUSBHostInterface` as supporting device requests, and the DriverKit interface API exposes `DeviceRequest` directly on an interface.
- An interface session is exclusive to one service, but this is per-interface. The Mbox 2 interface 6 is the interface already demonstrated to be ordinarily openable while Apple's audio service owns interfaces 1–5.

This creates a potentially useful, non-displacing route: use the already-free interface 6 as the client context for a device-recipient vendor control request on endpoint zero. It may allow the original Mbox-specific readiness handshake to be issued without opening the device object or taking interfaces 2, 4 or 5 away from Apple's audio service.

## Why this matters to the Mbox 2

The original Digidesign startup sequence performs:

1. USB configuration selection.
2. Interface rematching for interface numbers 0 and 6.
3. A vendor-specific readiness handshake.
4. Only after the handshake, creation of the audio engines.

The handshake request reconstructed from the original driver is:

- bmRequestType: `0xC0` (vendor, device recipient, IN)
- bRequest: `0x85`
- wValue: `1` for the `FirmwareHandshake(false)` path
- wIndex: `1`
- wLength: `1`
- expected response: one byte; response `0x01` causes a retry delay in the original driver.

Because this is a device-recipient request on endpoint zero, it does not address an endpoint belonging to interfaces 2, 4 or 5. Apple's documented interface-level control-request API is therefore a promising way to test the readiness step without claiming those streaming interfaces.

## What this does and does not solve

**Potentially solves:** access to endpoint zero for a device-recipient control request, using the already-openable interface 6 session, while leaving Apple's existing audio-interface sessions untouched.

**Does not itself solve:** access to isochronous endpoints 0x03, 0x85 and 0x86 on interfaces 2, 4 and 5. Apple documents interface sessions as exclusive to one service. The existing evidence still gives no supported basis for two independent clients simultaneously owning the same streaming interface.

**Possible system-level payoff:** if the missing streams are caused by the Mbox not having completed its vendor-specific ready transition before Apple's class driver probes it, a successful handshake through interface 6 might let Apple's own class driver publish the streams. This is a hypothesis to test, not an established outcome. It may instead require a class-driver re-probe, device re-enumeration, or a different startup sequence.

## Important API distinction

Do not confuse these paths:

- `IOUSBHostDevice`: device-level object/session, used to manage device state and endpoint-zero requests. Apple describes this as a way to prevent other drivers from changing device state while the object is maintained.
- `IOUSBHostInterface`: interface-level object/session. Apple's modern framework documents endpoint-zero device requests on this object as well as interface operations.
- Legacy `IOUSBLib` `USBDeviceOpen` / `USBInterfaceOpen`: documented as exclusive opens. The project's successful interface-6 test uses the interface-level route, not a device-wide seize.

The new investigation should therefore avoid opening an `IOUSBHostDevice` object merely to send the handshake if the interface-6 object can issue the same request.

## Safe next test design — not yet run

No USB request has been sent as part of this research. A future test would need explicit user approval because the vendor request may change device readiness state.

1. Keep the existing read-only ownership observer and verify interfaces 1–5 remain owned by Apple's service and interface 6 remains ordinarily available.
2. Open only interface 6 using the already-tested ordinary, non-seize path.
3. From that interface object, issue exactly one endpoint-zero device-recipient request matching the original handshake bytes above; do not change configuration, alternate settings, or streaming interfaces.
4. Record the exact IOReturn, bytes transferred, response byte, IORegistry lifecycle, CoreAudio device/stream publication and LED observations.
5. Do not retry, reset, re-enumerate or start isochronous I/O automatically. Any retry policy or follow-on action requires a separate decision.
6. If the handshake response indicates readiness, observe whether Apple's audio service publishes streams without taking ownership away from it. If not, investigate a supported Apple class-driver re-probe path before considering any ownership intervention.

## Ownership conclusion

A true shared open of the same streaming interface is not established. Apple's DriverKit documentation says only one service at a time may open an `IOUSBHostInterface` session, and the modern `IOUSBHostObject` initializer fails if the corresponding kernel device/interface is already open for exclusive access.

However, **the device-recipient control path is not necessarily blocked by streaming-interface ownership**. Interface 6 may provide a legitimate endpoint-zero route for the Mbox readiness handshake. This is the best new no-seize avenue identified in this pass and should be tested before concluding that Apple must be displaced.

## Apple references

- [IOUSBHostInterface](https://developer.apple.com/documentation/iousbhost/iousbhostinterface) — interface object; supports device requests.
- [IOUSBHostObject](https://developer.apple.com/documentation/iousbhost/iousbhostobject) — base object for endpoint-zero requests.
- [sendDeviceRequest:error:](https://developer.apple.com/documentation/iousbhost/iousbhostobject/senddevicerequest:error:) — synchronous request on the default control endpoint.
- [IOUSBHostObject.initWithIOService:options:queue:error:interestHandler:](https://developer.apple.com/documentation/iousbhost/iousbhostobject/initwithioservice:options:queue:error:interesthandler:) — object creation and exclusive ownership note.
- [IOUSBHostInterface.Open](https://developer.apple.com/documentation/usbdriverkit/iousbhostinterface/open) — DriverKit interface sessions are single-service.
- [IOUSBLib.h](https://github.com/apple-oss-distributions/IOUSBFamily/blob/main/IOUSBFamily/Headers/IOUSBLib.h) — legacy USBDeviceOpen / USBInterfaceOpen exclusivity semantics.
