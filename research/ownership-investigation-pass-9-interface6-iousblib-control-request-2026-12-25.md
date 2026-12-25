# Ownership investigation pass 9 — interface-6 IOUSBLib control request

Date: 2026-12-25

## Executive result

**The interface-6 route holds up as a technically valid, tightly bounded experiment. It is not yet a proven readiness workaround.**

The companion app already has the correct legacy IOUSBLib mechanism available:

1. Find the registered `IOUSBHostInterface` service for interface 6.
2. Obtain `IOUSBInterfaceInterface500` through the service's published IOCFPlugInTypes mapping.
3. Open only interface 6 with ordinary `USBInterfaceOpen` (no seize).
4. Call `IOUSBInterfaceInterface500::ControlRequestTO` with `pipeRef=0`, which selects the device's default control pipe (endpoint zero).
5. Close and release interface 6 immediately after the single request.

This is materially different from opening `IOUSBDeviceInterface` and issuing a device-level request. The request recipient remains the device; interface 6 is only the already-open IOUSBLib context through which the default control pipe is reached.

## API review and correction

### API actually used by the app

The current implementation calls `Mbox2InterfaceControlRequestTO500` in `Mbox2USBPluginBridge.m`. That wrapper constructs an `IOUSBDevRequestTO` and calls:

```c
(*interface)->ControlRequestTO(interface, 0, &request);
```

The zero pipe reference is the default device control pipe. Apple's open-source `IOUSBLib.h` documents interface control requests on pipe zero and reports `kIOReturnNotOpen` when the interface is not open for exclusive access. This app opens interface 6 ordinarily before calling the wrapper, so the required interface-open precondition is met.

The request fields are:

| Field | Value | Meaning |
|---|---:|---|
| bmRequestType | `0xC0` | Vendor-specific, device-to-host, device recipient |
| bRequest | `0x85` | Mbox 2 vendor request |
| wValue | `0x0001` | Original `FirmwareHandshake(false)` argument encoding |
| wIndex | `0x0001` | Vendor request parameter; not interface number 1 or 6 |
| wLength | `1` | One response byte |
| pipeRef | `0` | Default control endpoint, endpoint zero |

The recipient bits in `0xC0` are zero, so this is a device-recipient request. It does not address interface 6 as the USB recipient and does not submit data to the streaming endpoints.

### API naming distinction

Apple's `USBDriverKit` documentation also exposes `IOUSBHostInterface::DeviceRequest`, but that is the DriverKit API surface. It should not be used as evidence that this app's user-space implementation is calling that method. The companion app currently uses IOUSBLib's `IOUSBInterfaceInterface500::ControlRequestTO` obtained from an `IOUSBHostInterface` registry service.

This distinction matters because the project excludes a DriverKit/dext implementation from its main plan.

## Reconcile with earlier hardware tests

The December 7 runtime note records:

- Build 2: one request through `IOUSBDeviceInterface182::DeviceRequestTO` returned success, one byte transferred, response `0x01`.
- Build 3: the device-level polling path received two further `0x01` replies and then returned `kIOReturnNoDevice` on attempt 3. The USB `sessionID` and IORegistry service ID differed from the pre-test snapshot.

Those tests used the parent-device interface, not the interface-6 `ControlRequestTO(pipeRef=0)` route described here. They therefore do not prove that the interface-6 route fails. Equally, the earlier tests are a strong reason not to repeat the polling sequence.

The original Mavericks driver retries on response byte `0x01`, but its method returns void and does not expose an affirmative readiness result. A one-byte `0x01` response is not proof that initialization completed.

## Why the route is worth one controlled test

- Interface 6 has already been shown to open through ordinary user-space access while `usbaudiod` owns the audio interfaces.
- The app can use the already-open interface-6 handle without opening the parent device or interfaces 2, 4 or 5.
- IOUSBLib explicitly provides a control request on the default device control pipe from an open interface handle.
- The request is a single one-byte IN transfer; no endpoint pipe creation, alternate-setting change, configuration request, reset, or streaming transfer is needed.

This does not prove that the device accepts the request in this context, that the request will avoid a session change, or that Apple's audio driver will subsequently publish valid streams. Those are the experimental questions.

## Companion app implementation

The temporary Debug section now contains the interface-6 readiness experiment and its test protocol. The implementation:

- Requires interface 6 to be initialized first through the normal open path.
- Sends exactly one `0xC0/0x85` request with `wValue=1`, `wIndex=1`, `wLength=1`, through `ControlRequestTO(pipeRef=0)`.
- Records IOReturn, transferred byte count, response byte and elapsed time.
- Closes and releases the interface-6 handle immediately after the transfer, recording both cleanup results.
- Marks the interface state as requiring reinitialization before another diagnostic.
- Does not poll, retry, open the parent device, open interfaces 2/4/5, change configuration or alternate settings, or reset the Mbox.

The former 31-request polling action has been removed from the app and its model/service path. The Linux 18-byte `wIndex=0` query remains a separate experimental control request and must not be run as part of the same interface-6 readiness test pass.

The Debug disclosure is explicitly temporary and is intended to disappear before version 1.x. The normal Hardware and Audio surfaces remain outside it.

## Test protocol and interpretation

1. Capture a read-only baseline: USB service IDs/session ID, ownership of interfaces 1–5, interface 6 state, and CoreAudio device/stream/channel publication.
2. In the app, run **Check USB Connection** to open interface 6 normally.
3. Confirm no audio-interface open test or other USB diagnostic is running.
4. Explicitly confirm **Send One Original Mac Readiness Request**. The app sends exactly one request.
5. Record IOReturn, transferred bytes, response byte, elapsed time, close/release results, and any USB/CoreAudio lifecycle changes.
6. Let the interface-6 handle close automatically; collect a second read-only USB/CoreAudio snapshot.
7. If the transfer fails with `kIOReturnNoDevice`, the USB session or service ID changes, the device disappears, or interface 6 cannot close cleanly, stop all USB activity. Do not retry or run another control request in that pass.

Interpretation:

- **Strong positive:** request completes, interface cleanup succeeds, USB service/session remains stable, and Apple's CoreAudio device publishes valid input/output streams and channels which remain present after the interface-6 handle is closed.
- **Partial:** request completes and cleanup succeeds, but the response is `0x01` or CoreAudio streams remain absent. This proves only that the control transfer worked; it does not establish readiness or solve the ownership problem.
- **Negative/inconclusive:** request fails, the service/session changes, or cleanup fails. Preserve the logs and stop; do not infer the cause or retry.
- A response other than `0x01` only means the legacy polling loop would stop. It is not, by itself, proof of successful hardware initialization.

## Decision

Keep the interface-6 route as the next preferred, low-disruption hardware experiment. Keep the ownership workstream **Orange** until a stable post-request CoreAudio stream publication is observed, or until the project-owned ordinary-open route has been proven.

No hardware was accessed while preparing this pass. No request, configuration change, reset, alternate-setting change, firmware write, or EEPROM operation was performed.
