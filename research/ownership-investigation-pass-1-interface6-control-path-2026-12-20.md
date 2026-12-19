# Ownership investigation pass 1 — interface-6 device-control route

Date: 2026-12-20
Branch: `design/mbox2-integrated-replacement`

## End-of-pass verdict

**VIABLE AS A CONTROL/INITIALISATION EXPERIMENT; NOT YET A SOLUTION TO AUDIO-INTERFACE OWNERSHIP.**

The route has a real, documented API basis and the project has already demonstrated ordinary interface-6 access plus endpoint-zero control transfers. The original Mbox 2 readiness request is a device-recipient request, so it is technically compatible with being sent through interface 6's default control pipe without opening interfaces 2, 4 or 5.

The critical missing evidence is a successful run of the original one-byte vendor request through the already-open interface-6 handle. The recorded successful handshake was sent using ordinary device-level `USBDeviceOpen`, not through interface 6. A later interface-6 handshake method exists in source, but no runtime result for that method is recorded.

## 1. What is already proven on the target Mac

The project records these separate, successful hardware results:

1. An ordinary `IOUSBHostInterface` object for interface 6 was opened using `IOUSBHostObjectInitOptionsNone`.
2. Through that interface object, the project sent a standard, read-only device-descriptor GET_DESCRIPTOR request via inherited `sendDeviceRequest`; all 18 bytes returned correctly.
3. A later IOUSBLib implementation opened interface 6 with ordinary `USBInterfaceOpen` and reported successful initialisation.
4. The project source contains an interface-level control-transfer wrapper using `IOUSBInterfaceInterface500.ControlRequestTO` with `pipeRef = 0`, i.e. the default device control pipe.

These are meaningful demonstrations of a non-seizing interface-level route. They are distinct from opening the device object and do not prove that all vendor requests are accepted through the interface client.

## 2. The important evidence correction

The recorded successful original Mbox handshake on 30 November and the December 7 bounded poll used ordinary device-level `USBDeviceOpen` followed by `IOUSBDeviceInterface182.DeviceRequestTO`.

- One request succeeded and returned one byte `0x01`.
- The bounded poll received two further successful `0x01` replies, then stopped on `kIOReturnNoDevice`.
- Afterward, the Mbox still appeared in IORegistry, but its service ID and USB `sessionID` had changed.
- No reset/re-enumeration request was issued; the cause of the session change was not established.

Therefore those results prove that the vendor request works through the device-level path, but **do not prove** that the same request succeeds through interface 6.

The source currently includes `performInterface6FirmwareHandshakeProbe()`, which calls `Mbox2InterfaceControlRequestTO500` using the already-open interface-6 handle. This is the correct code path to investigate, but the fetched session records do not document it being run.

## 3. Why endpoint zero is the right control path

Apple documents `IOUSBHostInterface.DeviceRequest` as a synchronous request to the device on the default control endpoint. Apple's modern `IOUSBHostInterface` inherits the default-control-endpoint request methods from `IOUSBHostObject`.

The legacy IOUSBLib interface API independently exposes `ControlRequestTO`; Apple’s IOUSBLib header says to use `pipeRef=0` for the default device control pipe. The project's wrapper uses exactly this convention.

The original Mavericks request is:

- `bmRequestType = 0xC0`: vendor-specific, device-to-host, **device recipient**.
- `bRequest = 0x85`.
- `wValue = 0x0001`.
- `wIndex = 0x0001`.
- `wLength = 1`.

Because the recipient bits select the **device**, `wIndex=1` is a vendor-protocol parameter; it is not an instruction to address USB interface 1. The request travels on endpoint zero. It does not address the isochronous endpoints on interfaces 2, 4 or 5.

## 4. What this avoids — and what it cannot avoid

The interface-6 route can potentially send device-level control traffic while leaving Apple's audio-interface sessions untouched. This is the key non-displacing advantage.

It does not provide a way to submit isochronous transfers to endpoints 0x03, 0x85 or 0x86 on interfaces 2, 4 and 5. Apple's USB interface session is exclusive to one service at a time. No supported shared-open mechanism for those same streaming interfaces has been identified.

The device-level `IOUSBHostDevice` object is a different ownership scope. Apple's documentation says maintaining it prevents other drivers from changing device state. It is not the preferred route for this experiment. The existing interface-6 handle is narrower.

## 5. Main uncertainty: what happens after the handshake?

The original Digidesign startup sequence performs configuration selection, rematches interfaces 0 and 6, sends the handshake, and then creates its own audio engines. It does not depend on Apple's generic USB Audio class driver.

The generic Apple driver may already have probed the descriptors and published an empty CoreAudio device before our late handshake. A vendor request succeeding after that point does not guarantee Apple's driver will re-read descriptors or rebuild its stream objects.

Three outcomes are possible:

1. **Best case:** the handshake changes device readiness in place and Apple's already-attached service begins exposing valid streams without losing ownership.
2. **Intermediate case:** the handshake makes the device ready, but Apple's class driver needs a supported re-match or device re-enumeration before it publishes streams.
3. **Negative case:** the handshake response is only a status poll, or readiness does not control Apple's stream publication; the zero-stream problem has another cause.

No documented public API has yet been identified that tells Apple's private `usbaudiod` service to re-probe a particular already-matched USB audio interface after a vendor request. A physical disconnect/reconnect is a normal matching cycle but may also reset the firmware state; a USB reset is more disruptive and is not authorised.

## 6. Important API/sandbox distinction

There are two API routes in the project history:

- Modern `IOUSBHostInterface` object with inherited endpoint-zero request methods. This was successfully opened for interface 6 and used for standard descriptor reads.
- Legacy IOUSBLib `IOUSBInterfaceInterface500` with `ControlRequestTO(pipeRef: 0)`. This is implemented in the Objective-C bridge and called by the Swift interface-6 handshake probe.

The November 25 session record says IOUSBHost object construction had previously failed at `IOServiceOpen` in the app's sandbox context, while IOUSBLib was the working active route. Therefore the practical next test should use the existing IOUSBLib interface-6 path, not switch back to a new IOUSBHost implementation.

## 7. Next investigation sequence

### Static work — no hardware required

1. Verify the exact interface-6 control wrapper and the current call site in the active branch.
2. Check whether the interface-6 probe is actually exposed in the app UI or remains dormant diagnostic code.
3. Compare the interface-level control request's request struct layout, endian conversion, timeouts and completion semantics with the already successful device-level request.
4. Inspect macOS USB logs and the December 7 session-ID change evidence to determine whether the prior poll's `kIOReturnNoDevice` followed a device re-enumeration, service termination, or a transient interface/client error.
5. Determine whether Apple exposes any supported class-driver rematching/restart mechanism short of device reset, disconnect/reconnect, a codeless DEXT, or Endpoint Security.

### If the user later approves a hardware test

The narrowest test is one request only, sent through the already-open interface-6 IOUSBLib handle:

`0xC0 / 0x85, wValue=1, wIndex=1, wLength=1`.

Do not run the polling loop. Capture the IOReturn, transferred byte count, response byte, USB session ID before/after, IORegistry service lifecycle, CoreAudio stream publication and LEDs. Stop immediately on any error or session change. No SET_CONFIGURATION, SET_INTERFACE, reset, re-enumeration, retry loop, interface 2/4/5 open, or isochronous transfer is part of this test.

This is a state-changing/vendor-specific hardware operation and requires explicit user approval. It has not been run in this pass.

## 8. Sources

- Apple `IOUSBHostInterface` and its `DeviceRequest` method:
  https://developer.apple.com/documentation/usbdriverkit/iousbhostinterface
  https://developer.apple.com/documentation/usbdriverkit/iousbhostinterface/devicerequest
- Apple modern `IOUSBHostInterface`:
  https://developer.apple.com/documentation/iousbhost/iousbhostinterface
- Apple IOUSBLib header, `ControlRequestTO` and pipe-zero documentation:
  https://github.com/apple-oss-distributions/IOUSBFamily/blob/main/IOUSBFamily/Headers/IOUSBLib.h
- Apple exclusive IOUSBHost object ownership:
  https://developer.apple.com/documentation/iousbhost/iousbhostobject/initwithioservice%3Aoptions%3Aqueue%3Aerror%3Ainteresthandler%3A
- Apple single-service interface session:
  https://developer.apple.com/documentation/usbdriverkit/iousbhostinterface/open
- Project runtime evidence:
  `docs/session-record-2026-11-30.md`
  `research/milestone-1-usb-startup-2026-12-07.md`
  `research/usb-control-transfer-session-2026-11-19.md`
  `Mbox2Control/Services/Mbox2USBService.swift`
  `Mbox2Control/Mbox2USBPluginBridge.m`
