# Candidate original handshake through the already-open interface 6

**Date:** 19 December 2026  
**Scope:** Research/design only. No hardware request was sent while preparing this note.

## Finding

The project has two independent pieces of evidence for interface 6:

1. The modern `IOUSBHostInterface` test initialised and opened interface 6 with ordinary options, then sent standard device-recipient GET_DESCRIPTOR requests through the default control endpoint.
2. The existing Mbox2Control service also has an ordinary-open `IOUSBInterfaceInterface500` handle for interface 6. It retains that handle as `usbInterface`.

Apple documents two relevant APIs:

- `IOUSBHostInterface` inherits `sendDeviceRequest:data:bytesTransferred:completionTimeout:error:` from `IOUSBHostObject`. This sends a synchronous request on the device's default control endpoint.
- The legacy `IOUSBInterfaceInterface182` and later interfaces expose `ControlRequestTO`. Apple specifies that `pipeRef = 0` selects the default device control pipe. The current service uses `IOUSBInterfaceInterface500`, so this method family is available on the retained interface-6 handle.

The second route is particularly attractive because the existing service already opens interface 6 ordinarily. It may be possible to issue the vendor request through `ControlRequestTO(interface6, pipeRef=0, ...)` without calling `USBDeviceOpen()` at all. This is a control transfer on endpoint zero, not an endpoint transfer on interface 6's interrupt or bulk pipes. Apple's documentation notes that a standard request which changes device state requires the device to be open; the Mbox request is vendor-specific rather than a standard USB request, so that specific rule does not itself establish a need for `USBDeviceOpen()`. It also does not guarantee that the vendor request is harmless.

## Candidate one-shot request

The original Mac driver's `FirmwareHandshake(false)` request, as recovered from the legacy driver, is:

| Field | Value |
|---|---:|
| bmRequestType | `0xC0` — vendor, device-to-host, device recipient |
| bRequest | `0x85` |
| wValue | `0x0001` |
| wIndex | `0x0001` |
| wLength | `1` byte |

Preferred implementation order:

1. Reuse the already-open `IOUSBInterfaceInterface500` handle for interface 6.
2. Call its `ControlRequestTO` method with `pipeRef = 0` and the exact request above.
3. Supply a one-byte receive buffer and the explicit no-data/completion timeout values already used by the manual diagnostic (300 ms / 1000 ms).
4. Record the IOReturn, actual byte count, returned byte, and elapsed time.
5. Close/release interface 6 using the existing cleanup path.

The alternative is to use the already-proven `IOUSBHostInterface` interface-6 object and its inherited `sendDeviceRequest:data:bytesTransferred:completionTimeout:error:` method. That method has a single completion-timeout parameter rather than the two separate timeout values in the existing IOUSBLib diagnostic.

The request fields must use the same USB little-endian representation as the existing IOUSBLib request helper. Do not change byte order based on assumptions.

Do not begin with the original driver's approximately 30-poll retry loop. First establish whether one request can be completed through interface 6 and what the response means. In the recovered original polling logic, response `0x01` is a retry marker; it is not proof that the device is ready. A non-retry response exits the polling loop, but must still be interpreted in the context of the full startup sequence.

## Why this is materially different from the existing manual probe

The current Swift diagnostic's `performFirmwareHandshakeProbe()` opens an IOUSBLib device interface using ordinary `USBDeviceOpen()`, then sends the request through that device interface. The interface-6 method would instead use the existing ordinarily opened interface handle and its default control pipe.

This distinction matters because the project has already established ordinary access to interface 6, while the audio interfaces 2, 4 and 5 are owned by Apple's audio service. It avoids asking for ownership of the whole device merely to send one device-recipient control request.

The candidate path must not:
- call `USBDeviceOpen()` or `USBDeviceOpenSeize()`;
- initialise or open interfaces 2, 4 or 5;
- use any seize/capture option;
- change configuration or alternate settings;
- reset, detach, re-enumerate, or terminate `usbaudiod`;
- start any audio endpoint transfer.

## Important limitations and risk

This is a candidate, not a confirmed workaround. Apple's API documents that the interface-level method sends the request through the default control pipe, but does not promise that a vendor-specific request is harmless to this device or independent of the class driver's own control traffic. The device has one default control endpoint; the host stack may serialize requests, but this test must not assume that concurrent control transactions are harmless.

The vendor request's exact effect on the device is not fully established. Even though it is an IN request with a one-byte response, it may advance or alter internal device state. A failed or timed-out request may also leave the state uncertain. The user's previously observed brief CoreAudio appearance/disappearance, pop, and LED change must not be attributed to this request unless a timestamped capture establishes that correlation.

A single response of `0x01` is not a successful handshake. Do not automatically repeat the request, set rates, select alternate settings, or run the complete original startup sequence as a consequence of this one-shot test.

## Interpretation matrix

| Result | Interpretation | Next action |
|---|---|---|
| Interface 6 cannot be initialised/opened ordinarily | The proven access path is unavailable in the current device state | Stop; no fallback to capture/seize |
| Request completes, 1 byte is `0x01` | Request path works; original driver's retry condition remains active | Record only; do not claim ready |
| Request completes, 1 byte is not `0x01` | Request path works and original polling would leave its retry loop | Preserve exact value; compare with disassembly before any follow-up |
| Request completes with zero or unexpected length | Incomplete/ambiguous control transaction | Stop; do not retry automatically |
| Request times out or returns an error | No handshake result established | Stop and preserve the error; do not switch to device seize or another request path |
| USB/CoreAudio lifecycle changes during or after request | Possible device/driver interaction, not yet causal proof | Correlate monotonic timestamps and observer log |

## Relationship to the ownership blocker

This does **not** solve ownership of the audio interfaces. Apple's USB host APIs use exclusive sessions for interface access; an ordinary client cannot share interfaces 2, 4 and 5 while the class driver owns them. Interface 6 is useful here only as an already-available route to the default control endpoint.

The experiment is valuable because it may answer a narrower question without taking over audio interfaces: can the original Mbox-specific readiness request be issued successfully while Apple's USB Audio driver remains in place?

If the answer is yes, the next question is whether that device-side readiness change allows Apple's own class driver to publish stable streams. It still would not justify a custom direct-USB streaming engine.

## Approval boundary

No hardware request was sent to create this note. Any live one-shot test must be explicitly described and approved immediately before execution, with the Mbox connected and the lifecycle observer running if the user agrees.

## API verification against Apple's published IOUSBFamily header

The exact interface version used by this project is `IOUSBInterfaceInterface500`. Apple's published `IOUSBLib.h` source defines `ControlRequestTO` in the version-500 interface vtable and documents:
- `pipeRef = 0` as the default control pipe on the device;
- the request structure as `IOUSBDevRequestTO`;
- the interface-level request method as available from interface version 182 onward;
- the interface must be open for exclusive access for the request to succeed.

The same header documents `USBInterfaceOpen` as the ordinary open operation and separately exposes `USBInterfaceOpenSeize`. The new probe calls only the former through the existing interface-6 lifecycle; it never calls the seize method.

Apple also says a standard request that changes device state requires the device interface. The Mbox `0xC0/0x85` transaction is vendor-specific, device-to-host, and one byte long. This distinction means the documentation does not impose the standard-request device-open rule on this request. It is not a guarantee that the device firmware accepts the request through this route or that the request is harmless.

Source: Apple's open-source [IOUSBFamily/IOUSBLib.h](https://github.com/apple-oss-distributions/IOUSBFamily/blob/main/IOUSBFamily/Headers/IOUSBLib.h), and the Apple API reference for [ControlRequestTO](https://developer.apple.com/documentation/iokit/iousbinterfaceinterface182/1558963-controlrequestto).

## Source change prepared

The branch now contains a manual-only method, `performInterface6FirmwareHandshakeProbe()`, which:
- requires the existing interface-6 handle to be initialised and open;
- calls the interface-500 `ControlRequestTO` function with `pipeRef = 0`;
- sends exactly one `0xC0/0x85`, `wValue=1`, `wIndex=1`, `wLength=1` request;
- uses the existing 300ms no-data and 1000ms completion timeout convention;
- returns the IOReturn, byte count, byte received, and monotonic elapsed time;
- does not call the device-level `USBDeviceOpen`, poll, or touch interfaces 2/4/5.

A separate macOS CI workflow now compiles the Objective-C IOUSBLib bridge against the SDK, parses the Swift service file, and type-checks the service with its bridging header. This is a source-level build check only, not a hardware test or a full app build.
