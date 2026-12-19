# macOS USB ownership and the native Apple USB Audio path

**Date:** 18 December 2026  
**Scope:** Supported user-space access to the standard Mbox 2 on modern macOS. Research only; no hardware operations.

## Executive conclusion

There are two different paths, and they should not be conflated:

1. **Use Apple's built-in USB Audio class driver.** The Mbox 2 default alt-3 descriptors are, on paper, close to patterns Apple documents as supported: Type I PCM, synchronous capture endpoints, asynchronous playback with an explicit feedback endpoint, and a three-byte full-speed feedback packet. The current fact that macOS briefly recognises the device but publishes no stable streams is therefore worth investigating as a device-initialisation/handshake problem, not proof that the class-driver route is inherently incompatible.
2. **Own the audio USB interfaces directly from a custom user-space engine.** Apple's USB interface APIs require exclusive interface access. If `usbaudiod` owns interfaces 2, 4 and 5, a second process cannot submit their isochronous transfers through ordinary `USBInterfaceOpen()`. `USBInterfaceOpenSeize()` attempts to get the current client to close the interface; that is a forced takeover and is excluded by the current project constraints.

A custom AudioServerPlugIn that needs direct USB access and must prevent Apple's class driver from binding normally needs Apple's codeless dext matching mechanism. That is also excluded by the current constraints. Therefore the direct-interface custom-engine path remains blocked unless a supported ordinary ownership route is found.

## 1. Apple USB API ownership rules

Apple's archived `IOUSBDeviceInterface` reference states:
- `USBDeviceOpen()` opens the device for exclusive access.
- `DeviceRequest()` sends a request on the default control pipe but returns `kIOReturnNotOpen` if the device is not open for exclusive access.
- The documentation says the device must be open before issuing `DeviceRequest()`.

Apple's `IOUSBInterfaceInterface` reference states:
- `USBInterfaceOpen()` opens the interface for exclusive access.
- Pipe operations such as `ReadIsochPipeAsync()` require the interface to be open; the interface's pipes do not exist for the client until then.
- `USBInterfaceOpenSeize()` attempts to get another client to close the interface before returning. This is explicitly not an ordinary shared-open mechanism.

This means:
- Registry enumeration and descriptor inspection do not require interface ownership.
- A second client cannot share an already-open interface for isochronous audio I/O.
- A device-level control request is separate from interface streaming, but still requires a successful ordinary device-level open.
- Do not treat a third-party libusb workaround that attempts a control request after an exclusive-open failure as a supported guarantee. Apple documents `DeviceRequest()` as returning `kIOReturnNotOpen` when the device is not open.

References:
- Apple `IOUSBDeviceInterface`: https://leopard-adc.pepas.com/documentation/Darwin/Reference/IOKit/IOUSBLib_h/Classes/IOUSBDeviceInterface/index.html
- Apple `IOUSBInterfaceInterface`: https://leopard-adc.pepas.com/documentation/Darwin/Reference/IOKit/IOUSBLib_h/Classes/IOUSBInterfaceInterface/index.html
- Apple USB Device Interface Guide: https://developer.apple.com/library/archive/documentation/DeviceDrivers/Conceptual/USBBook/USBDeviceInterfaces/USBDevInterfaces.html

## 2. The Mbox 2 default alt-3 profile is not obviously outside Apple's USB Audio support

Apple TN3190 documents support for:
- Audio Device Class 1 Type I PCM;
- synchronous data endpoints;
- asynchronous data endpoints;
- explicit feedback for asynchronous output;
- a three-byte feedback payload at full speed;
- Type III IEC1937 AC-3.

The Mbox 2 default alt-3 profile has:
- Type I PCM, two channels per endpoint, three-byte subframes, 24-bit resolution;
- interfaces 4 and 5 as synchronous capture endpoints `0x85 IN` and `0x86 IN`;
- interface 2 as an asynchronous playback endpoint `0x03 OUT`;
- an associated explicit-feedback endpoint `0x83 IN`, three bytes, linked through `bSynchAddress`;
- full-speed USB.

Important distinction: TN3190 says Apple's USB Audio driver does not support **adaptive IN endpoints that require an explicit feedback endpoint**. The Mbox 2 capture endpoints are synchronous, not adaptive IN endpoints. Its playback endpoint is asynchronous OUT with explicit feedback, which TN3190 describes as a supported synchronization pattern. That adaptive-IN limitation should not be misapplied to the Mbox 2 default profile.

The descriptors therefore do not reveal an obvious format/synchronization incompatibility with Apple's built-in USB Audio driver. This does not prove that Apple's driver will accept the device's complete descriptor topology or its firmware state.

Reference:
- Apple TN3190: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations

## 3. Why the native class-driver path deserves one more investigation

The current observations are:
- macOS recognises the Mbox 2 device;
- the device appears only briefly in Audio MIDI Setup and then disappears;
- no stable input/output streams are published;
- the original Digidesign driver performs a vendor-specific `C0/85` firmware/handshake poll before creating its audio engines;
- the standard Mbox 2 is a class-described USB Audio device, and its default alt-3 endpoint pattern is not obviously unsupported by Apple's documented USB Audio model.

A plausible hypothesis is that the device needs its original handshake/initialisation before the Apple class driver can keep the device active or publish usable streams. This remains a hypothesis. It is not established that the handshake alone will make Apple's class driver publish four inputs and two outputs.

If the native class driver can be made to expose stable streams after the original handshake, it could provide audio without a custom process opening interfaces 2, 4 and 5. That would avoid the direct-interface ownership conflict. The device's actual channel count and stream publication must be verified; no stream publication should be confused with completed USB audio transfers.

## 4. Previously built control-only probe and what is still unknown

The project already has a device-level USB interface bridge and manual handshake probe in `Mbox2Control/Services/Mbox2USBService.swift`:
- it calls ordinary `USBDeviceOpen()`, not `USBDeviceOpenSeize()`;
- the `DeviceRequestTO` bridge returns the actual `wLenDone` transfer count;
- the user previously reported that the ordinary device-level open test succeeded;
- the retrieved record does not establish whether `usbaudiod` was actively holding interfaces 2, 4 and 5 during that particular device-open test;
- a one-shot `C0/85` probe was built and approved, but no result was recorded: no status, transferred byte count, response byte or associated Audio MIDI Setup/LED observation.

The original `FirmwareHandshake(false)` interpretation matters: response byte `1` is the retry/poll response; another response exits the polling loop. The original function is void, so a completed poll does not by itself prove that firmware is ready or that audio streams are active.

The existing one-shot Swift probe initially passed 1000 ms for both timeout parameters. It has now been corrected on this branch to the previously specified 300 ms no-data timeout and 1000 ms completion timeout. It remains a manual probe and has not been run.

When hardware work resumes, the remaining sequence is:
1. Do not repeat the already-reported ordinary device-open test unless the concurrent `usbaudiod` ownership state needs to be established.
2. If the control pipe is open, a benign standard `GET_DESCRIPTOR` can verify control-pipe access without changing device state.
3. Only with explicit user approval, send the one-shot original `C0/85` request with the agreed timeout values; record status, `wLenDone` and response byte exactly.
4. Observe whether Apple's own USB Audio driver then publishes stable streams. Do not try to open interfaces 2, 4 or 5 from the custom process.

This can answer whether a control-only handshake helps the native Apple driver. It cannot prove that a second process can stream audio from interfaces owned by `usbaudiod`.

Any later hardware test must be preceded by an explicit warning and approval. No hardware test is authorised by this research note.

## 5. Direct custom-engine feasibility under current constraints

For direct USB audio:
- `USBInterfaceOpen()` is exclusive and is already known to fail on the claimed audio interfaces.
- `ReadIsochPipeAsync()` and `WriteIsochPipeAsync()` require an open interface.
- `USBInterfaceOpenSeize()` is a takeover attempt and is prohibited.
- Apple TN3190 says a custom AudioServerPlugIn with no dext must provide/install a codeless dext to inhibit the Apple USB Audio class driver.
- The codeless dext path is currently excluded.

Therefore there is no established supported route for a second user-space process to submit the Mbox 2 audio isochronous transfers while `usbaudiod` owns those interfaces. The native class-driver path is the only promising no-dext alternative identified so far.

## 6. Replacement-driver decision

Keep two independent milestones:

**Milestone A — native-driver investigation**
- establish whether ordinary device-level open succeeds while the class driver owns audio interfaces;
- if so, test the original handshake only with explicit approval;
- verify stable CoreAudio stream publication and actual input/output activity.

**Milestone B — custom direct-USB engine**
- proceed only if a supported ordinary interface-ownership path is established;
- otherwise mark direct custom streaming blocked under the current no-seize/no-dext constraints rather than disguising a takeover as a workaround.

No SIGTERM to `usbaudiod`, no `USBDeviceOpenSeize()`, no `USBInterfaceOpenSeize()`, no forced reconfiguration, no SIP reduction, and no DriverKit/deext path is proposed.
