# Apple USB-audio ownership: viable paths and decision gates

**Research date:** 16 December 2026  
**Target:** Standard Digidesign Mbox 2, VID 0x0dba / PID 0x3000, bcdDevice 0x0138  
**Scope:** Resolve the modern macOS ownership conflict without DriverKit/dext, SIP changes, USB seize, or stopping Apple's audio service. Static research only; no hardware requests or ownership changes performed in this pass.

## Executive conclusion

The ownership problem is not one problem. It is two different problems that must not be conflated:

1. **Who owns the USB AudioStreaming interfaces (2, 4 and 5)?** Apple's `usbaudiod` owns them on the modern Mac. Ordinary user-space `USBInterfaceOpen()` cannot open an interface already opened exclusively by another service.
2. **Who provides Core Audio streams?** Apple already matches the Mbox 2's AudioControl/AudioStreaming interfaces, but historical Core Audio inventory reports no usable streams/formats. Ownership by Apple's class driver is not itself proof that the device is operational.

The most promising route under the current constraints is therefore **not to take the audio interfaces away from Apple**. It is to determine whether the Mbox can be brought into its operational state through a bounded device-level control path, after which Apple's built-in USB Audio class driver may expose the streams itself.

This is a hypothesis to validate, not a working solution yet.

## 1. Apple API ownership rules

### Legacy IOUSBLib

Apple's published `IOUSBLib.h` distinguishes device-level and interface-level exclusivity:

- `USBDeviceOpen()` opens the USB device for exclusive access and is required before device-state-changing requests through `DeviceRequest()`.
- `DeviceRequest()` sends a request through endpoint zero.
- `USBInterfaceOpen()` opens a particular interface for exclusive access.
- Isochronous transfers require the relevant interface to be open.
- `USBInterfaceOpenSeize()` and `USBDeviceOpenSeize()` explicitly try to make another client close its session. These are excluded from this project.

Source: https://github.com/apple-oss-distributions/IOUSBFamily/blob/main/IOUSBFamily/Headers/IOUSBLib.h

### Modern IOUSBHost

Apple's app-process IOUSBHost framework supports device requests through the default control endpoint. Its `IOUSBHostInterface` inherits from `IOUSBHostObject`, which provides device-request methods. The Mbox 2 project has already demonstrated that an ordinary open of interface 6 can issue standard, read-only endpoint-zero GET_DESCRIPTOR requests.

Sources:
- https://developer.apple.com/documentation/iousbhost/
- https://developer.apple.com/documentation/iousbhost/iousbhostinterface
- https://developer.apple.com/documentation/iousbhost/iousbhostobject/senddevicerequest%3Aerror%3A

**Important limitation:** Apple's public API documentation does not establish that arbitrary vendor-specific endpoint-zero requests are safe while `usbaudiod` is active, nor that they cannot disrupt the class driver's state. The successful standard descriptor reads do not prove vendor-request safety.

## 2. Existing Mbox-specific evidence

### Interface ownership

Historical M1 Pro IORegistry and open tests show:

- `usbaudiod` is associated with Mbox USB interfaces 1–5.
- Interfaces 2, 4 and 5 are required by the ordinary PCM audio path.
- Ordinary opens of those interfaces returned `kIOReturnExclusiveAccess`.
- Interface 6 is vendor-specific and has been opened successfully with ordinary access.
- Interface 6 carries interrupt/bulk endpoints used for non-audio control/MIDI functions.

Project evidence:
- https://github.com/Jezzagitnz/mbox2-resurrection/blob/mbox2-matt-integration/research/modern-macos-usb-device-vs-interface-access-boundary-2026-12-16.md
- https://github.com/Jezzagitnz/mbox2-resurrection/blob/mbox2-matt-integration/research/modern-macos-interface-6-endpoint-discovery-2026-11-19.md

### One successful ordinary device-level firmware-handshake request

The 30 November session record documents one successful request using ordinary `USBDeviceOpen()`, not seize:

| Field | Value |
|---|---:|
| bmRequestType | 0xC0 |
| bRequest | 0x85 |
| wValue | 0x0001 |
| wIndex | 0x0001 |
| wLength | 1 |
| Result | success, one byte transferred |
| Response | 0x01 |

This is valuable because it proves that the Mavericks-style endpoint-zero request has succeeded at least once through an ordinary device-level session. It does **not** prove that the device completed initialisation: the original Mavericks code treats response 0x01 as a retry/wait state, then proceeds through further interface-rematching and audio-engine creation gates. The session record does not establish that Apple's class driver subsequently exposed streams.

Source:
https://github.com/Jezzagitnz/mbox2-resurrection/blob/mbox2-matt-integration/docs/session-record-2026-11-30.md

There is also a separate later report of a request path returning 0x01 and then losing the USB session with `kIOReturnNoDevice`. Its exact cause has not been established. Do not repeat that sequence or infer that it was a normal firmware re-enumeration.

### What the original driver requires after the handshake

The recovered Mavericks path is not just a successful control request. It performs interface rematching for interfaces 0 and 6, then the firmware handshake, then the concrete `RayDevice::CreateAudioEngines()` path. The engine later obtains and configures its stream interfaces.

This is why a one-byte 0x01 response cannot be treated as “boot complete”.

## 3. Candidate ownership strategies

### Strategy A — Let Apple's USB Audio class driver own and stream the audio interfaces

**Status: primary hypothesis; not yet demonstrated.**

The Mbox 2 advertises standard USB Audio class interfaces. The captured PCM descriptors include Type I, two-channel, 24-bit audio with 8–48 kHz rate range. Apple's TN3190 documents support for USB Audio Class Type I PCM formats and recommends using the built-in class driver where possible.

Potential sequence:
1. Keep `usbaudiod` attached to interfaces 1–5.
2. Use only the already-available ordinary user-space control path to perform the Mbox-specific device initialisation, if and when a specific request is reviewed and approved.
3. Do not open interfaces 2, 4 or 5 from our process.
4. Re-enumerate Core Audio's device/stream/format inventory without resetting or changing the USB configuration.
5. If Apple now publishes real input/output streams, use Core Audio's device I/O path and leave USB isochronous transfers to Apple's driver.

Why this is attractive:
- It avoids the exclusive interface conflict rather than fighting it.
- It uses Apple's supported USB Audio implementation for isochronous traffic.
- It keeps the user-space process responsible only for the Mbox-specific control/initialisation protocol.
- It avoids the unsupported idea of running two independent clients against the same isochronous endpoints.

Unproven gates:
- Whether the Mbox-specific handshake can be completed safely while `usbaudiod` remains active.
- Whether Apple’s USB Audio driver accepts the Mbox's exact descriptors and class-control behaviour.
- Whether the absence of Core Audio streams is due to the Mbox not being initialised, descriptor limitations, or a driver compatibility issue.
- Whether the class driver notices a change in device readiness without physical re-enumeration.

### Strategy B — Custom AudioServerPlugIn plus app-process IOUSBHost streaming

**Status: blocked by current ownership and Apple’s documented matching model.**

This approach would need our process to open interfaces 2, 4 and 5 and issue isochronous transfers. It cannot simply coexist with Apple's exclusive interface sessions. The Eleven Rack approach is not directly portable: Matt's audio interfaces are vendor-specific and not matched by Apple's USB Audio class driver, whereas the Mbox's are AudioStreaming-class interfaces.

Apple's TN3190 is explicit: if an AudioServerPlugIn with no dext needs to replace Apple's USB Audio class driver, it must provide/install a codeless dext setting `InhibitAudioClassDriver`. That is outside the agreed constraints.

Sources:
- https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations
- https://github.com/Matt-Housley/eleven-rack-driver/issues/2#issuecomment-7697458821

**Conclusion:** Do not continue trying to open Apple-owned interfaces from an app-process transport. A non-forcing ordinary open that returns exclusive access is a hard stop, not a reason to try seize or another API wrapper.

### Strategy C — Change firmware so the device is natively class-compliant/initialised for Apple's driver

**Status: parallel contingency; feasibility not proven.**

A firmware change could potentially make the device enter a state where Apple's native class driver can expose the standard audio interfaces without a custom USB audio transport. However, we do not yet know whether the limitation is firmware state, descriptor compatibility, or the class driver's interpretation of the existing descriptors.

Any firmware route must:
- Preserve a verified recovery path and an untouched working firmware/device.
- Be analysed statically first.
- Avoid flashing until the exact payload, updater protocol, target identity, recovery method and brick risk are independently understood and explicitly approved.

Do not assume that a newer vendor firmware release creates a class-compliant mode. The official v1.43 release notes and community reports must be treated separately from that hypothesis.

### Strategy D — Force ownership away from Apple

**Status: rejected.**

No `USBDeviceOpenSeize()`, `USBInterfaceOpenSeize()`, service termination, interface eviction, DriverKit/dext, codeless dext, SIP change, or Reduced Security path. These are not to be revisited as “fallbacks” under the current project decision.

## 4. The most useful next experiment — only after approval

The next meaningful hardware experiment is not an interface-open test. It is a controlled “Apple-owned audio” test:

**Precondition:** obtain a fresh read-only ownership snapshot and Core Audio inventory from the M1 Pro, with the Mbox connected. Record the current device identity and confirm that Apple still owns interfaces 1–5.

**Then, only if separately approved:** issue exactly one documented Mavericks-style control request using ordinary device-level access, not seize. Do not add a polling loop, reset, configuration change, alternate-setting change, or Linux boot sequence. Record the request fields, return status, transferred bytes, response, device identity and Apple ownership immediately afterward.

**Finally:** re-query Core Audio only. Do not open audio interfaces or start endpoint transfers. Compare whether Core Audio has acquired actual streams/formats while `usbaudiod` retains ownership.

A successful response of 0x01 is a protocol observation, not an initialisation success. If the device disappears, the request fails, ownership changes unexpectedly, or the Core Audio inventory remains empty, stop and preserve the evidence.

## 5. Decision table

| Evidence after approved control step | Interpretation | Next action |
|---|---|---|
| Apple still owns interfaces; Core Audio now exposes streams/formats | Native Apple class-driver route may work | Test Core Audio I/O separately; keep USB interfaces untouched |
| Apple still owns interfaces; no streams/formats | Initialisation alone did not solve publication | Investigate descriptor/class-driver compatibility and firmware hypothesis |
| Device disappears or re-enumerates | Control request has a significant lifecycle effect or error | Stop; capture logs and determine exact cause before any retry |
| Device-level ordinary open is exclusive | Another client holds device-level session | Do not seize; investigate whether existing interface-6 IOUSBHost request path can be used safely |
| Apple no longer owns interfaces without an intentional supported change | Unexpected state transition | Stop; do not open/stream; preserve IORegistry and logs |

## 6. Current conclusion

There is no documented, supported “share an already-open isochronous USB interface with another ordinary user-space process” mechanism in the reviewed Apple APIs. The direct custom-streaming path therefore cannot overcome `usbaudiod` ownership under the current constraints.

The plausible way through is to **avoid needing those interfaces at all**: initialise the Mbox at the device-control layer and let Apple's native USB Audio driver stream the audio. The 30 November ordinary device-level handshake result makes this a concrete line of investigation, but the post-handshake Apple Core Audio stream publication test has not yet been demonstrated.

If that route fails because Apple’s class driver cannot parse or operate the Mbox’s descriptors, the remaining credible alternatives are firmware modification (carefully gated) or changing the project's explicit constraints. There is no honest basis yet to claim that a pure app-process custom audio transport can take over the interfaces without a dext or disruption.

## Sources

- Apple TN3190, USB audio design and class-driver matching: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations
- Apple IOUSBFamily headers, device/interface exclusivity and endpoint-zero requests: https://github.com/apple-oss-distributions/IOUSBFamily/blob/main/IOUSBFamily/Headers/IOUSBLib.h
- Apple IOUSBHost framework: https://developer.apple.com/documentation/iousbhost/
- Apple IOUSBHostObject device requests: https://developer.apple.com/documentation/iousbhost/iousbhostobject
- Apple IOUSBHostInterface: https://developer.apple.com/documentation/iousbhost/iousbhostinterface
- Matt Housley, Eleven Rack ownership/transport discussion: https://github.com/Matt-Housley/eleven-rack-driver/issues/2#issuecomment-7697458821
- Project, 30 November successful one-shot handshake record: https://github.com/Jezzagitnz/mbox2-resurrection/blob/mbox2-matt-integration/docs/session-record-2026-11-30.md
- Project, 16 December USB ownership boundary: https://github.com/Jezzagitnz/mbox2-resurrection/blob/mbox2-matt-integration/research/modern-macos-usb-device-vs-interface-access-boundary-2026-12-16.md


## 7. New cross-check: Linux does not use the Mbox 2 descriptors as a normal generic USB-audio function

A further source audit of the upstream Linux USB-audio quirk implementation materially changes the assessment of Strategy A.

The Linux Mbox 2 quirk table does not let the generic descriptor parser build the audio function in the ordinary way. It explicitly:

- Ignores interface 0.
- Ignores AudioControl interface 1.
- Creates a fixed playback stream on interface 2, alternate setting 2, endpoint 0x03, stereo 24-bit packed samples at 48 kHz.
- Ignores interface 3.
- Creates a fixed capture stream on interface 4, alternate setting 2, endpoint 0x85, stereo 24-bit packed samples at 48 kHz.
- Ignores interface 5.
- Creates the MIDI function on interface 6 using endpoints 0x02 OUT and 0x81 IN.

The corresponding Linux boot quirk separately states that the Mbox 2 needs to load onboard firmware and that the driver must wait a few seconds for initialisation. It checks for the 646-byte configuration descriptor, polls a distinct 18-byte boot-status request (`0xC0 / 0x85`, value 1, index 0), then invokes a separate setup routine which sends class endpoint sample-frequency controls for endpoints 0x85, 0x86 and 0x03 at 48 kHz.

Sources:
- Linux Mbox 2 fixed-endpoint quirk table: https://github.com/torvalds/linux/blob/master/sound/usb/quirks-table.h
- Linux Mbox 2 boot and 48 kHz setup quirk: https://github.com/torvalds/linux/blob/master/sound/usb/quirks.c (see `mbox2_setup_48_24_magic` and `snd_usb_mbox2_boot_quirk`)

### Why this matters to Apple's ownership

This is strong evidence that the Mbox 2 is not handled as a straightforward, self-describing generic USB Audio function by at least one mature host implementation. Linux has device-specific code to bypass the normal class topology, ignore several interfaces, and construct fixed audio streams manually.

That does **not** prove Apple's driver cannot handle it. Apple may have different parsing behaviour or a vendor quirk not visible in public documentation. But it makes the historical absence of Core Audio streams more significant: Apple's driver can own the interfaces while still failing to construct usable streams from this device's descriptors.

Consequently, Strategy A must be split into two independent gates:

1. **Boot/readiness gate:** can the Mbox be safely brought to the state expected by the original driver?
2. **Class-driver parsing gate:** after readiness, can Apple's USB Audio driver derive actual input/output streams from the Mbox's descriptors without a device-specific quirk?

A successful boot request alone will not solve the second gate if Apple cannot parse the descriptor topology. If the class-driver parsing gate fails, our app-process custom transport still cannot take the audio interfaces while `usbaudiod` owns them. That would leave firmware/descriptor transformation as the only currently identified no-dext avenue, unless the project constraints change.

### Important separation of protocol sequences

The Linux request is not interchangeable with the Mavericks handshake:

| Sequence | Request | Index | Length | Meaning |
|---|---|---:|---:|---|
| Mavericks `FirmwareHandshake(false)` | `0xC0 / 0x85`, value 1 | 1 | 1 byte | One-byte status; response 0x01 is a retry/wait state in the recovered code |
| Linux boot quirk | `0xC0 / 0x85`, value 1 | 0 | 18 bytes | Separate boot-status exchange; Linux interprets 0x01 as loading and 0x02 as ready |

The Linux routine then performs additional class endpoint requests. Those later requests are state-changing and are not authorised for execution on the Mbox in this project. This section records source behaviour only; it is not a hardware test recipe.

### Updated confidence

- Apple owns the audio interfaces: **confirmed historically**.
- A custom app-process stream engine can open those same interfaces concurrently: **contradicted by exclusive-open behaviour**.
- Apple's built-in class driver can publish streams after Mbox initialisation: **possible but unproven; now less certain**.
- Apple's generic class driver can parse the Mbox descriptors without a device-specific quirk: **unproven and materially doubtful in light of Linux's explicit fixed-endpoint quirk**.
- Firmware changes that produce a standard, self-describing USB Audio function could bypass both the ownership conflict and Apple's parser limitation: **plausible but entirely unproven**.

The next static pass should inspect the exact Mbox 2 descriptor bytes against Apple's TN3190 requirements, especially the AudioControl topology, terminal links, class-specific descriptors, alternate-setting format descriptors and endpoint synchronization/usage attributes. The 646-byte total and interface class codes alone are not enough to establish USB Audio Class compliance.


## 8. Apple ADC1 clock-model limitation is directly relevant to the Mbox 2

Apple TN3190 adds another compatibility risk. The Mbox 2 is a full-speed USB 1.1 device and its AudioStreaming interface protocol fields are zero, consistent with USB Audio Class 1.0 / ADC1 rather than UAC2.

Apple's TN3190 explains that ADC1 does not provide a robust way to describe and resolve clocks for individual audio streams. Clocking information is embedded in each stream's Format Type descriptor and programmed using that stream's data endpoint. Apple's USB Audio driver attempts to infer the clocking model from the sample-rate lists and synchronization type of the data endpoints, but Apple explicitly says this inference is not always possible.

That matters because the Mbox 2 exposes several separate AudioStreaming interfaces, while the recovered legacy driver and Linux quirk do not use the raw descriptors in the same way:
- The legacy driver selects interfaces 2, 4 and 5 for the ordinary PCM mode.
- Linux ignores interface 5 and manually constructs a fixed 48 kHz / 24-bit stream on interface 2 (playback) and interface 4 (capture).
- The hardware descriptors advertise a continuous 8–48 kHz rate range, while the legacy driver's valid-rate table identifies 44.1 and 48 kHz, and Linux pins its quirk to 48 kHz.

This is a plausible reason Apple's generic parser could attach to the interfaces yet fail to publish useful stream formats. It is not yet a proven cause: the exact class-specific AudioControl topology, terminal links, format descriptor bytes, and endpoint synchronization attributes still need a byte-level comparison.

Source:
https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations

**Updated interpretation:** the native Apple-driver path remains the cleanest way to avoid interface ownership conflict, but its descriptor/clock inference compatibility is now a serious independent risk. The next static task is not more attempts to open interfaces; it is a full byte-for-byte descriptor audit against ADC1 and Apple's TN3190, especially clocking and endpoint synchronization.


## 9. Descriptor evidence preservation requirement

The 19 November record says the complete 646-byte descriptor was saved locally as `/tmp/mbox2_configuration_descriptor.bin` and parsed offline. The parsed interface/endpoint summary is preserved in the repository, but the raw binary itself has not yet been verified as committed to the repository or the durable hardware-evidence archive.

Before making a definitive Apple ADC1 compatibility judgment, recover or reacquire that exact 646-byte descriptor using a standard read-only GET_DESCRIPTOR operation and preserve:
- The raw 646-byte binary fixture in the repository (or a versioned research artifact).
- Its SHA-256 digest.
- The parsed descriptor report with byte offsets and parent/child relationships.
- The source host, macOS build, device VID/PID/bcdDevice, USB location and capture date.

Do not reconstruct missing bytes from the parsed summary. If the original `/tmp` file no longer exists, a new read-only capture is required. No vendor request, configuration change, alternate-setting change or interface takeover is needed for this descriptor recovery.
