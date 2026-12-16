# User-space driver feasibility gate: modern macOS USB-audio ownership and AudioServerPlugIn — 16 December 2026

## Executive finding

The original Mbox 2 boot sequence is now substantially reconstructed. The largest unresolved user-space hurdle is not missing protocol knowledge: it is the macOS ownership boundary for the three interfaces required by the original engine (2 playback, 4 and 5 capture), combined with Apple's documented requirement for an inhibit-matching dext when an AudioServerPlugIn replaces the built-in USB Audio class driver.

This is a genuine architecture gate under the project's current constraints. The project must not claim that a plain AudioServerPlugIn plus a separate user-space USB process can simply take over interfaces 2/4/5 while Apple's `usbaudiod` owns them.

## 1. Confirmed original Mbox 2 topology

The original driver defaults to Internal clock, AC3 off, alternate setting 3:

- Interface 2: playback OUT endpoint 0x03 and 3-byte feedback IN endpoint 0x83.
- Interface 4: capture IN endpoint 0x85.
- Interface 5: capture IN endpoint 0x86.
- Interface 3 remains disabled in the standard default mode.

This yields 2 output channels and 4 input channels in the original driver model. The USB configuration descriptor and original driver's stream/alternate tables have already been decoded; this is not a discovery task to repeat.

## 2. What modern macOS ownership evidence says

The 19 November 2026 IORegistry capture recorded `UsbExclusiveOwner = "pid 84971, usbaudiod"` on interfaces 1–5, including all three required audio interfaces 2/4/5. Interface 6 had no owner property and ordinary access to that vendor-specific interface was previously demonstrated for read-only descriptor work.

The owner PID and state are historical, not current. The Mac is currently unavailable, so a fresh owner read has not been possible. The first next-host check remains a read-only inspection of `UsbExclusiveOwner` for interfaces 2, 4 and 5. If any required interface still names `usbaudiod`, no open attempt should be made.

The original IOUSBFamily source and Matt Housley's direct explanation of the Eleven Rack implementation clarify two distinct operations: an ordinary device-level open can succeed even when another driver owns an interface, but an ordinary open of an owned interface is exclusive. Seize is not a guaranteed force-close; it requests that the current owner close and can still fail if the owner does not release the interface. The project does not need or permit that fallback. No process termination, service eviction, reset, re-enumeration, SIP change or DriverKit detour is an acceptable workaround.

## 3. Apple's AudioServerPlugIn requirement changes the architecture assessment

Apple's current TN3190 states:

> If your driver is an AudioServerPlugin with no dext, you must provide and install a codeless dext to inhibit loading of the Apple USB audio driver.

The `InhibitAudioClassDriver` property is attached to the `IOUSBHostDevice` service; when true, Apple's USB Audio driver will not load or provide audio services for the device.

This is directly relevant: a custom AudioServerPlugIn without the corresponding inhibit-matching dext does not get to assume it owns the USB audio interfaces. The user's standing decision excludes the DriverKit/dext path, paid Apple developer membership route, and weakened macOS security. We must preserve that decision rather than quietly make the dext a prerequisite.

Matt's 14 December reply on the Eleven Rack project is an especially useful comparison. His architecture uses the same broad pattern (HAL plug-in + ordinary user-space USB engine + shared memory), and he confirms that plain interface opens work because the Eleven Rack's audio-streaming interfaces are vendor-specific and no Apple audio driver matches them. He explicitly warns that if AppleUSBAudio matches the Mbox's audio-streaming interfaces, that is the real problem and seize is not the solution. This is the key hardware-specific difference: the Eleven Rack precedent validates the user-space plumbing, but it does not prove the Mbox 2 can obtain its audio interfaces. See https://github.com/Matt-Housley/eleven-rack-driver/issues/2#issuecomment-7697458821.

Apple also documents that macOS Tahoe 26 and later no longer publish the old IOAudioFamily-based `AppleUSBAudioEngine`, `AppleUSBAudioDevice`, and `AppleUSBAudioStream` IORegistry services. The Mbox target host is reported as macOS 27. Therefore old IOAudioFamily registry inspection is not a valid modern-host success test. Use Core Audio object/stream/format inventory and current IOUSBHost ownership data instead.

## 4. Remaining no-dext user-space options

Only two no-dext possibilities deserve continued investigation:

### A. Let Apple's built-in USB Audio path carry audio

The read-only Core Audio inventory utility has been repaired and its macOS compile workflow passed. It reports device identity, input/output stream objects, channel counts, sample rates, physical and virtual formats, active state, and hog PID. It does not start an IOProc, change formats, or open USB interfaces.

The saved modern inventory found no valid formats and no usable input/output channels. That makes this path currently unproven and apparently nonfunctional, but it needs a fresh Core Audio inventory on the target Mac before final rejection. The Mbox 2's legacy descriptors/firmware may not present a profile Apple's current class driver can use.

### B. Keep a separate user-space USB process for non-audio control only

Interface 6 is the one demonstrated ordinary-access path and is vendor-specific/MIDI-related in the Linux quirk. It may be useful for device-specific control if the exact protocol is established. It does not replace the need for an audio transport on interfaces 2/4/5.

A user-space process cannot use interface 6 to submit the original engine's playback/capture isochronous streams on interfaces it does not own. This is a control-plane helper possibility, not a complete audio-driver solution.

## 4A. New no-seize experiment: device-level open, without interface ownership

Matt's Eleven Rack explanation identifies an important distinction that the Mbox investigation should test directly:

- `USBDeviceOpen()` opens the device object, not interfaces 2/4/5.
- An interface-level class driver can continue to own its interface while a separate process holds an ordinary device-level open.
- This does **not** grant access to the isochronous pipes on interfaces 2/4/5. Those still require an ordinary exclusive interface session.

The current Mbox branch already contains an explicit manual `USBDeviceOpen()` / `USBDeviceClose()` diagnostic and a separate firmware-handshake polling control. The polling control must not be run again: the 7 December runtime record shows that an earlier bounded poll ended with `kIOReturnNoDevice` and a changed USB session identity, with no established cause. No additional vendor request is authorised or needed to answer the immediate ownership question.

To isolate the safe part, I added a standalone read-only probe:

- Reads `UsbExclusiveOwner` for Mbox interfaces 2, 4, 5 and 6.
- Performs one ordinary device-level `USBDeviceOpen()`, then immediately closes it.
- Never opens an interface, sends a control/endpoint request, changes configuration, resets/re-enumerates, captures, or seizes the device.

Files:
- `tools/mbox2-usb-ownership-probe.cpp`
- `tools/README-usb-ownership-probe.md`
- `.github/workflows/usb-ownership-probe.yml`

This test can establish whether the device-level control plane remains accessible while `usbaudiod` owns the audio interfaces. If it succeeds, it supports a carefully bounded device-recipient control path for future separately approved work. It does **not** solve audio streaming or permit interface access.

A separate, still-unproven possibility is that correctly completing the device's pre-audio boot state could make Apple's built-in USB Audio class driver publish usable Core Audio streams. The current 12 November observation shows the opposite state (no valid formats/channels), and the earlier vendor poll did not complete reliably. The Linux boot quirk also resets configuration after its 18-byte READY response; reproducing that reset is excluded unless separately reviewed and approved. This is a hypothesis to investigate from static boot-kext and descriptor evidence, not a proposed live action.

## 5. Consequence for the current user-space route

The current software work remains valuable and should continue:

- Preserve the decoded boot/configuration/stream topology and exact default alt-3 endpoint profile.
- Finish static reconstruction of the original interface service and transfer lifecycle, including the remaining power-state/stop and transfer details.
- Keep the AudioServerPlugIn ABI, shared-memory transport, time-addressed playback ring, and capture ring host-independent and testable.
- Resolve the WriteMix single-writer contract before wiring the playback ring into a real-time callback. Matt's Eleven Rack measurements prove interleaved client sample-time ranges; they do not prove simultaneous callback execution.
- Keep the Core Audio inventory read-only and run it on the Mac when available.
- Do not implement an audio-interface open/transfer path until a supported ownership route is demonstrated.

The architecture is therefore **not yet cleared for hardware integration**. This is an honest gate, not a reason to discard the protocol, ring, or HAL scaffolding.

## 6. How firmware could change the picture

A firmware replacement that presents a genuinely class-compliant USB Audio device may allow Apple's built-in class driver to own and stream the audio interfaces without a custom AudioServerPlugIn taking over those interfaces. This could bypass the no-dext ownership conflict and may ultimately be a simpler end-user experience.

There is now independent Linux source evidence that the standard Mbox 2 (VID:PID 0x0dba:0x3000) already has a 24-bit, three-byte stereo playback and capture path. That is encouraging, but it is not proof that a replacement firmware can expose the complete desired 2-out/4-in topology or that all low capture bits are valid.

The user's acceptance gate remains strict: genuine 24-bit capture, including valid low bits, is mandatory. A 16-bit-only capture mode is not an acceptable fallback. Firmware investigation remains static/research-only; no flash, EEPROM write, bootloader entry or experimental request is authorised.

## 7. Decision table

| Question | Current evidence | Status |
|---|---|---|
| Is original Mbox boot/configuration sequence understood? | Main stages, default preferences, interfaces, alternates, endpoints and rate targets decoded | Substantially reconstructed |
| Can the custom user-space engine ordinarily open required interfaces today? | Historical owner property names `usbaudiod` on 2/4/5; current owner state not refreshed | Blocked pending supported ownership path / fresh read |
| Can plain AudioServerPlugIn inhibit Apple's USB class driver without a dext? | TN3190 says no; a codeless dext is required | Conflicts with current project constraints |
| Does Apple's built-in class driver expose usable Mbox streams? | Saved Core Audio inventory reports no valid formats/channels; needs fresh target-host run | Unproven, currently negative |
| Can interface 6 alone provide audio? | It is vendor-specific/MIDI-related; audio endpoints are on 2/4/5 | No |
| Is 24-bit standard-device USB streaming plausible? | Linux quirk explicitly declares S24_3BE playback and capture | Strongly supported, not end-to-end validated |
| Is firmware replacement safe to attempt now? | No verified backup/recovery path or confirmed board silicon/routing | No; research only |

## 8. Next work in priority order

1. Continue static user-space driver reconstruction: original `performPowerStateChange` / `performStop`, service acquisition/unwind, and actual isochronous transfer implementation.
2. Continue static reconstruction of the original interface service and transfer lifecycle, including the remaining power-state/stop and transfer details; audit the current AudioServerPlugIn and USB bridge for any hidden assumption that interfaces 2/4/5 can be opened despite the ownership gate.
3. Keep the read-only Core Audio inventory ready for the next Mac session; use current Core Audio APIs, not removed IOAudioFamily registry services.
4. Investigate whether there is any supported, no-dext, no-seize, no-eviction way to use the built-in class-driver streams while retaining interface-6 control. If none exists, state the route's limitation plainly.
5. Keep firmware feasibility moving in parallel, focusing on standard-board TUSB silicon identification, actual PCB routing/clocking, and proof of 24-bit capture end-to-end.

## Sources

- Apple TN3190, especially `InhibitAudioClassDriver` and macOS Tahoe 26 IOAudioFamily changes: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations
- Apple IOUSBHostInterface open/session documentation: https://developer.apple.com/documentation/usbdriverkit/iousbhostinterface/open
- Matt Housley's explanation of device-open vs interface-open and why Eleven Rack differs: https://github.com/Matt-Housley/eleven-rack-driver/issues/2#issuecomment-7697458821
- Original IOUSBFamily ordinary-open/seize distinction: https://github.com/opensource-apple/IOUSBFamily/blob/master/IOUSBUserClient/Classes/IOUSBInterfaceUserClient.cpp
- Project ownership evidence: `research/modern-usb-interface-ownership-feasibility-gate-2026-12-15.md`
- Project default stream topology: `research/standard-mbox2-default-alt3-endpoint-map-2026-12-15.md`
- Project modern boot reconstruction: `research/modern-macos-boot-reconstruction-gap-analysis-2026-12-16.md`
- Standard-device Linux 24-bit evidence: `research/standard-mbox2-tusb3200c-firmware-feasibility-2026-12-16.md`

No USB operation, interface open, device reset, firmware operation, system-driver manipulation, or security change was performed for this report.


## 9. 16 December correction: Linux and Mac boot polls share the same request pair

A parameter-order audit of Linux's `snd_usb_ctl_msg()` call exposed an error in the earlier comparison. The Linux helper arguments are ordered as **request, requesttype, value, index, data, size**. Therefore the Mbox call:

```c
snd_usb_ctl_msg(dev, usb_rcvctrlpipe(dev, 0),
                0x85, 0xc0, 0x0001, 0x0000,
                &bootresponse, 0x0012);
```

means:

- `bmRequestType = 0xC0` (vendor, device-recipient, IN)
- `bRequest = 0x85`
- `wValue = 0x0001`
- `wIndex = 0x0000`
- `wLength = 18`

This is the **same bmRequestType/bRequest pair** as the separately reconstructed original Mac driver's one-byte `C0/85` handshake. It is not a request with bmRequestType 0x85 and bRequest 0xc0, as the earlier draft stated.

The parameter tuples are still materially different:

| Field | Original Mac handshake | Linux boot poll |
|---|---:|---:|
| bmRequestType | 0xC0 | 0xC0 |
| bRequest | 0x85 | 0x85 |
| wValue | bool + 1 (1 or 2) | 0x0001 |
| wIndex | 0x0001 | 0x0000 |
| wLength | 1 | 18 |
| Observed response interpretation | byte 0x01 causes retry | first byte 0x02 means BOOT_READY; 0x01 means BOOT_LOADING |

The common request pair strongly suggests related device-specific boot/status functionality, but the different index and transfer length mean we must **not** assume the transactions are interchangeable. The next static task is to recover the original driver's caller context and determine what index 0 versus index 1 selects, and whether the Mac's one-byte handshake is a separate post-boot stage.

This correction is based on static source reading only. No USB request, retry, configuration reset, alternate-setting change or other hardware operation was performed. The previously recorded bounded runtime poll remains a stop condition; do not repeat it based on this finding alone.

Source: Linux `snd_usb_mbox2_boot_quirk()` in https://github.com/torvalds/linux/blob/master/sound/usb/quirks.c and rendered argument labels at https://codebrowser.dev/linux/linux/sound/usb/quirks.c.html (lines 910 onward).


## 10. Refined diagnosis: why does Apple's USB Audio driver publish no formats?

The descriptor evidence narrows the question further. The already-captured 646-byte configuration is not merely a vendor-specific device with opaque audio pipes. It contains:

- AudioControl interface 1 (class 0x01/subclass 0x01).
- AudioStreaming interfaces 2–5 (class 0x01/subclass 0x02).
- PCM Type-I format descriptors with two channels, three-byte subframes and 24-bit samples, advertising 8–48 kHz.
- Streaming alternate settings 2 and 3 for interfaces 2, 4 and 5 (plus interface 3's additional special alternate setting).

Apple's service did match the AudioControl and AudioStreaming interfaces, and the observed interface entries had `AppleUSBAudioStreamPropertiesReady = Yes`. Yet Core Audio exposed no valid formats or channels. The observed interfaces were at alternate setting 0, which is expected while no stream is running and is not by itself evidence of a failure.

This gives us three plausible causes, in priority order:

1. **Device-specific boot stage incomplete.** Linux runs the Mbox-specific 18-byte `C0/85` boot-ready poll before refreshing the device descriptor, resetting configuration and applying its 48 kHz endpoint setup. macOS's generic class driver may match the descriptors but not know this vendor-specific sequence. The no-format symptom is consistent with this, but does not prove it.
2. **Apple parser rejects a non-standard descriptor/control detail.** Linux has a device-specific quirk, so the device may have a UAC1 deviation that Linux explicitly accommodates and Apple's generic driver does not. The raw descriptor and class-specific fields need byte-for-byte comparison against the USB Audio 1.0 requirements and Linux's parser expectations.
3. **The device reaches a valid boot state but Apple fails a later class-control or alternate-setting step.** The current logs were too sparse to distinguish this from the first two causes.

The best no-dext path is therefore not to force a custom engine onto interfaces 2/4/5. It is to determine whether the existing Apple class driver can be made to publish the device's already-described 24-bit streams by reaching the correct device state through a separately reviewed, device-recipient control path. The device-level open/close probe is only the first, non-invasive check; it does not send a request or prove that a subsequent control transfer can coexist with `usbaudiod`.

### Decision gate

- If Apple publishes valid 24-bit Core Audio streams after a supported, approved initialisation path, use Apple's driver for audio and retain the user-space process only for any proven non-audio control that is genuinely needed.
- If Apple still publishes no formats after the device is known to be in the correct state, inspect descriptor/parser incompatibility. Do not assume a custom AudioServerPlugIn can bypass interface ownership.
- If the only way to expose audio is to inhibit Apple's driver and claim interfaces 2/4/5, the custom user-space AudioServerPlugIn route is blocked under the present no-dext/no-seize/no-eviction constraints. At that point, firmware replacement that presents a class-compliant device becomes the practical alternative, subject to the strict genuine-24-bit-capture and safe-recovery gates.

No live device state was changed and no additional USB request was sent for this analysis.


## 11. Apple-platform research pass — 16 December 2026

This section deliberately prioritises Apple's own current documentation over Linux implementation details.

### 11.1 Apple confirms the hard limit on a custom AudioServerPlugIn

Apple TN3190 says a custom AudioServerPlugIn without a dext must still install a **codeless dext** to set `InhibitAudioClassDriver=true`. That property is attached to the device service and prevents Apple USB Audio from loading/providing audio services. There is no documented AudioServerPlugIn-only switch that allows the plug-in to coexist with AppleUSBAudio while taking over its streaming interfaces.

This confirms the architecture boundary: under the agreed no-DriverKit/no-dext constraint, we cannot build a custom AudioServerPlugIn that directly claims interfaces 2, 4 and 5 while Apple owns them. Do not spend further time trying to bypass this with a different HAL plug-in arrangement.

Apple recommends using its built-in USB Audio class driver where possible. Therefore the remaining user-space avenue should be reframed as **AppleUSBAudio owns audio; our ordinary user-space helper handles only the Mbox-specific control/bootstrap functions that can be accessed without disturbing the audio interfaces.**

### 11.2 Promising control-path distinction: interface session versus device session

Apple's IOUSBHost documentation distinguishes device sessions from interface sessions:

- `IOUSBHostDevice.Open` opens a device-level session; only one IOUSBHostDevice object at a time may hold that session.
- Child `IOUSBHostInterface` objects may hold simultaneous sessions.
- `IOUSBHostInterface.DeviceRequest` sends a request to the device's default control endpoint (EP0), not to an interface endpoint.
- The IOUSBHost framework exposes the same general user-space model for accessing custom/non-class-compliant interfaces.

Mbox interface 6 is vendor-specific and was previously observed without an Apple audio owner. This raises a concrete, Apple-native hypothesis: open **only interface 6** through IOUSBHost and issue an explicitly reviewed device-recipient control request through that interface's EP0 request method, while leaving Apple-owned interfaces 1–5 untouched.

This is materially different from opening IOUSBHostDevice, claiming interfaces 2/4/5, changing configuration, or selecting alternate settings. It could provide the narrow control channel needed to complete a Mbox-specific boot/status handshake while Apple's class driver retains the audio streaming interfaces.

Important limitations:
- Apple's documentation establishes that interface-scoped DeviceRequest uses EP0; it does not explicitly guarantee that arbitrary device-recipient vendor requests from interface 6 will coexist with every AppleUSBAudio transaction on the same EP0.
- EP0 is physically shared. Control requests must be serialized and restricted to the exact, justified request; no reset/configuration/alternate-setting/sample-rate writes in this experiment.
- The previously failed live poll remains a stop condition. This is a research hypothesis, not authorisation to repeat it.
- Device-level open is not the same as interface-6 open. Do not accidentally use an IOUSBHostDevice session as a shortcut.

### 11.3 macOS Tahoe 26 changes the inventory strategy

Apple TN3190 now states that, beginning with macOS Tahoe 26, Apple no longer publishes the legacy IOAudioFamily IORegistry services `AppleUSBAudioEngine`, `AppleUSBAudioDevice`, and `AppleUSBAudioStream`. Apple explicitly warns developers who depend on these services to update their software, and recommends contacting Apple Developer Support for guidance associating a Core Audio AudioObjectID with its USB `io_service_t`.

This matters because our earlier read-only inventory work used the legacy IORegistry view as an important source of stream details. On Tahoe 26, absence of those legacy services is expected and must not be mistaken for AppleUSBAudio failing to attach. The probe must be revised to use Core Audio's public AudioObject APIs for device, stream, format and channel enumeration, then use only supported association techniques to correlate the Core Audio device with USB identity. Legacy IORegistry properties may be logged opportunistically but cannot be a required input.

The next code task is therefore to make the inventory report two independent layers:
1. Core Audio public API: device exists, input/output streams exist, stream formats, channels, nominal rate and available rates.
2. USB service inventory: device/interface ownership and descriptors, without assuming deprecated AppleUSBAudio IOAudioFamily service nodes exist.

### 11.4 Apple USB Audio compatibility checklist for this descriptor

Apple TN3190 documents full support for input/output terminals and common Feature Unit mute/volume controls, but says Processing Units, Extension Units and Effect Units are unsupported and remain at defaults; Mixer Units are not manipulated by Apple's driver. For the Mbox descriptor, the next static task is to parse the actual AudioControl entity graph and check whether any unsupported unit is in the active path. The fact that an AudioStreaming interface is matched and marked ready does not prove its terminal-to-terminal path is publishable.

Apple TN3190 also recommends conforming to the relevant USB Audio Device Class specification. The Mbox PCM descriptors advertise Type-I, stereo, three-byte/24-bit samples, but we have not yet completed an Apple-specific descriptor conformance audit of:
- AudioControl header and total class-specific descriptor lengths;
- terminal IDs, source links and channel cluster consistency;
- Feature Unit descriptor lengths/control bitmaps and channel count;
- endpoint synchronization/usage attributes and feedback relationship;
- Type-I format descriptor consistency, sample-frequency encoding and alternate-setting endpoint maximum packet sizes;
- any class-specific request AppleUSBAudio may issue during initialisation.

The audit must compare the captured raw bytes against UAC1 and Apple's published support rules, not infer validity merely from Linux accepting the device.

### 11.5 Updated priority

1. Rework the read-only inventory for Tahoe 26 using public Core Audio APIs, and keep the USB registry scan separate.
2. Complete a byte-accurate UAC1 descriptor/entity graph audit against Apple's published support rules.
3. Map the exact original Mac driver's boot/control calls and determine whether interface-6 EP0 requests are sufficient, without device-level open or audio-interface ownership.
4. Only after a written request-by-request safety review and explicit user approval should any live control transfer be considered. No control request is authorised by this research update.

### Apple references

- TN3190, USB audio device design considerations: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations
- IOUSBHost framework: https://developer.apple.com/documentation/iousbhost
- IOUSBHostInterface: https://developer.apple.com/documentation/iousbhost/iousbhostinterface
- IOUSBHostDevice: https://developer.apple.com/documentation/iousbhost/iousbhostdevice
- IOUSBHostInterface DeviceRequest (default control endpoint): https://developer.apple.com/documentation/usbdriverkit/iousbhostinterface/devicerequest
- IOUSBHostDevice Open session semantics: https://developer.apple.com/documentation/usbdriverkit/iousbhostdevice/open

No USB transaction or device state change was performed during this research pass.


### 11.6 Stronger confirmation of the interface-6 control design in Apple's app framework

A closer reading of the **IOUSBHost framework for ordinary macOS apps** (not the DriverKit API) confirms the same design directly:

- `IOUSBHostInterface` inherits from `IOUSBHostObject`.
- `IOUSBHostObject` provides `sendDeviceRequest` and data-bearing/asynchronous device-request methods for the default control endpoint.
- `initWithIOService:options:queue:error:interestHandler:` accepts either an `IOUSBHostDevice` or an `IOUSBHostInterface` service.
- Apple documents that initialisation fails if that particular kernel service is already open for exclusive access.

This makes the proposal concrete: instantiate an ordinary-app `IOUSBHostInterface` object against the existing interface-6 service, not an `IOUSBHostDevice` object. If interface 6 remains unowned, this avoids requesting exclusive ownership of the device service or the Apple-owned audio interfaces. The inherited `sendDeviceRequest` method then targets EP0.

This is still not a guarantee that the Mbox's vendor request can be sent concurrently with Apple's class requests without side effects. The control endpoint is device-wide, and the request itself must be reviewed. But the public API supports the exact narrow shape we need; it is not necessary to invent a private IOKit path or take over interfaces 2/4/5.

### 11.7 Apple explicitly supports Type-I PCM, and documents an ADC1 clock-inference weakness

TN3190's supported-format table explicitly lists Type-I PCM as supported for both ADC1 and ADC2. The Mbox's descriptors advertise Type-I PCM with 3-byte subframes and 24-bit samples. This is encouraging: the broad format class is supported by Apple's driver, and there is no basis to assume Apple is inherently limited to 16-bit PCM. The remaining question is whether Apple's driver accepts this exact descriptor and publishes the 24-bit format.

More importantly, Apple calls out a known ADC1 limitation: ADC1 does not robustly describe how clocks are shared across individual streams. Apple says its driver attempts to infer the clocking model from each stream's sample-rate list and endpoint synchronization type, but it cannot always determine the intended architecture.

That is directly relevant to the Mbox, which exposes several separate AudioStreaming interfaces and multiple stereo paths. The descriptor audit must therefore pay special attention to whether the endpoint synchronization attributes and advertised rate lists allow Apple's inference logic to conclude that all Mbox streams share the intended clock. A malformed or ambiguous clock topology could explain why the interfaces match but Core Audio publishes no formats, without any interface-ownership failure at all.

This clock-model issue now ranks alongside (and potentially ahead of) the boot-state hypothesis. It is specifically documented by Apple, unlike our earlier Linux-derived boot theory.

### 11.8 Updated priority within the Apple-only investigation

1. Complete the UAC1 descriptor audit, with emphasis on ADC1 clock inference and endpoint synchronization attributes.
2. Update the read-only inventory to rely on public Core Audio AudioObject APIs, not legacy IOAudioFamily services removed on Tahoe 26.
3. Review the existing interface-6 user-space attachment against Apple's IOUSBHostObject initialisation and EP0 request semantics. Determine whether the existing code already uses the correct interface-scoped object rather than opening the device object.
4. Trace the original Mac driver's vendor-control calls to distinguish harmless status reads from state-changing writes. Do not issue any request until independently justified and explicitly approved.

Apple references added:
- Supported formats and ADC1 clocking limitations: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations
- IOUSBHostObject: https://developer.apple.com/documentation/iousbhost/iousbhostobject
- IOUSBHostObject initialisation and exclusive-service semantics: https://developer.apple.com/documentation/iousbhost/iousbhostobject/initwithioservice%3Aoptions%3Aqueue%3Aerror%3Ainteresthandler%3A
- IOUSBHostObject sendDeviceRequest: https://developer.apple.com/documentation/iousbhost/iousbhostobject/senddevicerequest%3Aerror%3A
- IOUSBHostInterface inherits IOUSBHostObject: https://developer.apple.com/documentation/iousbhost/iousbhostinterface

No live USB transaction was performed.
