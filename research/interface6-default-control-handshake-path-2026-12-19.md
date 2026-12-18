# Candidate original handshake through the already-open interface 6

**Date:** 19 December 2026  
**Scope:** Research/design only. No hardware request was sent while preparing this note.

## Finding

The 19 November hardware test already established that an ordinary `IOUSBHostInterface` object for standard Mbox 2 interface 6 can be initialised with `IOUSBHostObjectInitOptionsNone`, opened, and used to send a standard device-recipient GET_DESCRIPTOR request through the default control endpoint. The complete device descriptor was returned and the interface was released normally.

Apple documents `IOUSBHostInterface` as inheriting from `IOUSBHostObject`. The inherited `sendDeviceRequest:data:bytesTransferred:completionTimeout:error:` method sends a synchronous request on the device's default control endpoint. This is not an endpoint transfer on interface 6's interrupt or bulk pipes.

That creates a candidate route for the original Mbox 2 vendor control request which avoids opening the device-level IOUSBLib interface and, importantly, does not require opening audio interfaces 2, 4 or 5.

## Candidate one-shot request

The original Mac driver's `FirmwareHandshake(false)` request, as recovered from the legacy driver, is:

| Field | Value |
|---|---:|
| bmRequestType | `0xC0` — vendor, device-to-host, device recipient |
| bRequest | `0x85` |
| wValue | `0x0001` |
| wIndex | `0x0001` |
| wLength | `1` byte |

The request should be sent once, through the already-open interface-6 `IOUSBHostInterface` object, with a one-byte receive buffer. Record the API result, IOReturn/error, actual byte count, returned byte, and elapsed time. Use the same explicit USB little-endian field conversion convention established by the successful descriptor-request implementation.

Do not begin with the original driver's approximately 30-poll retry loop. First establish whether one request can be completed through interface 6 and what the response means. In the recovered original polling logic, response `0x01` is a retry marker; it is not proof that the device is ready. A non-retry response exits the polling loop, but must still be interpreted in the context of the full startup sequence.

## Why this is materially different from the existing manual probe

The current Swift diagnostic's `performFirmwareHandshakeProbe()` opens an IOUSBLib device interface using ordinary `USBDeviceOpen()`, then sends the request through that device interface. The proposed path instead reuses the modern IOUSBHost interface-6 access route already proven on this hardware.

The candidate path must not:
- call `USBDeviceOpen()` or `USBDeviceOpenSeize()`;
- initialise or open interfaces 2, 4 or 5;
- use any seize/capture option;
- change configuration or alternate settings;
- reset, detach, re-enumerate, or terminate `usbaudiod`;
- start any audio endpoint transfer.

## Important limitations and risk

This is a candidate, not a confirmed workaround. Apple documents the request as using the default control endpoint, but does not promise that a vendor-specific request is harmless to this device or independent of the class driver's own control traffic. The device has one default control endpoint; the host stack may serialize requests, but this test must not assume that concurrent control transactions are harmless.

The vendor request's exact effect on the device is not fully established. Even though it is an IN request with a one-byte response, it may advance or alter internal device state. A failed or timed-out request may also leave the state uncertain. The user's previously observed brief CoreAudio appearance/disappearance, pop, and LED change must not be attributed to this request unless a timestamped capture establishes that correlation.

A single response of `0x01` is not a successful handshake. Do not automatically repeat the request, set rates, select alternate settings, or run the complete original startup sequence as a consequence of this one-shot test.

## Interpretation matrix

| Result | Interpretation | Next action |
|---|---|---|
| Interface 6 cannot be initialised ordinarily | The proven access path is unavailable in the current device state | Stop; no fallback to capture/seize |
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