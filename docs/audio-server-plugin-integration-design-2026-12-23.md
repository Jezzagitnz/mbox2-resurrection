# AudioServerPlugIn integration design notes

Date: 2026-12-23

## Target topology

The intended HAL device is one standard Digidesign Mbox 2 with one four-channel input stream and one two-channel output stream. The USB engine remains an ordinary user-space process. The AudioServerPlugIn is a separate, sandboxed Core Audio process hosted by coreaudiod. The shared transport boundary remains float32; the USB side remains packed signed 24-bit big-endian PCM.

Apple's current sample, **Creating an Audio Server Driver Plug-in**, is a standard-C AudioServerPlugIn sample that publishes a working 2-in/2-out float32 device at 44.1 and 48 kHz. It is a better starting reference for the HAL object model than the DriverKit sample. The Mbox 2 stream topology and transport are project-specific.

References:
- Apple sample: https://developer.apple.com/documentation/coreaudio/creating-an-audio-server-driver-plug-in
- Apple driver interface: https://developer.apple.com/documentation/coreaudio/audioserverplugindriverinterface
- Apple IO operation callback: https://developer.apple.com/documentation/coreaudio/audioserverplugindriverinterface/doiooperation

## Real-time callback contract

Apple defines `DoIOOperation` as a nonblocking callback. The host supplies the stream object, client ID, operation ID, frame count, and `AudioServerPlugInIOCycleInfo`. The cycle info includes distinct input and output sample-time positions.

The project adapter in `protocol/include/mbox2/hal_audio_bridge.h` is designed for this boundary:

- `ReadInput`: drain the four-channel capture FIFO into the HAL input buffer. Explicitly zero-fill underruns.
- `WriteMix`: publish the stereo buffer at `mOutputTime.mSampleTime`; do not append in callback arrival order.
- The bridge does no allocation, locking, mapping, USB I/O, logging, or client-HAL calls.

The PCM boundary between the USB engine and this float32 HAL transport is now explicit in `protocol/include/mbox2/pcm_conversion.h`:

- Capture: packed signed S24_3BE from the analogue and S/PDIF pairs becomes one four-channel interleaved float32 `Mbox2CaptureFrame`.
- Playback: stereo float32 `Mbox2PlaybackFrame` becomes packed S24_3BE while preserving its absolute sample time.
- Quantization is deterministic: NaN becomes silence, infinities/out-of-range values saturate, and finite values round to nearest with half values away from zero.

The conversion functions and ring bridge pass the 27-test protocol suite. `pcm_ring_bridge.h` drains the aligned analogue/S/PDIF packed capture pair into the shared float32 capture FIFO after preflighting FIFO capacity, and converts absolute-time float32 playback frames into the packed S24 USB ring. Missing playback frames are written as silence. These helpers run on the USB/bridge worker, not in the real-time HAL callback. They are now a tested ring-to-ring integration layer, but are not yet called by the live USB process or AudioServerPlugIn lifecycle.

### Line 6 community driver: user-space daemon plus AudioServerPlugIn

The public community project [pbannykh/line6-coreaudio](https://github.com/pbannykh/line6-coreaudio) is a particularly close architecture reference. It is not an official Line 6 product and is not affiliated with Line 6. It targets the POD X3/POD X3 Live, whose protocol note identifies the USB device as vendor-specific class `0xFF` rather than USB Audio Class. The repository demonstrates that the macOS class audio driver is not used, although its protocol note is not a complete per-interface descriptor dump; confirm exact interface class/subclass values before treating it as a direct matching comparison. Its macOS implementation demonstrates:

- A user-space daemon using libusb isochronous transfers to read the hardware.
- A separate CoreAudio `AudioServerPlugIn` bundle loaded by `coreaudiod`.
- A POSIX shared-memory single-producer/single-consumer ring between the daemon and plug-in.
- Ad-hoc signing and personal installation without a kernel extension, DriverKit extension or paid Developer ID account.
- On-demand user LaunchAgent lifecycle and automatic device presence monitoring.

The project is capture-only; its README explicitly says playback is not implemented. It also reports a faint click every few minutes because its host-clock HAL timeline is not locked to the device sample clock. Those limitations are important: this is evidence for the *architecture*, not a usable Mbox 2 driver. Our ABI v2 sample/host-time tuple and frame-aligned clock work are intended to avoid that free-running-clock weakness, and our target must support both capture and playback.

The upstream libusb macOS backend's `libusb/os/darwin_usb.c` claims interfaces with `USBInterfaceOpen()` and does not call `USBInterfaceOpenSeize()`. The project therefore provides a concrete example of a user-space daemon using ordinary interface opens, rather than a seize-based ownership takeover. Its device is vendor-specific, so it does not face the Mbox 2's current `usbaudiod` class-driver conflict.

The Line 6 daemon also sends silence on its OUT endpoint because the POD X3 specifically requires an OUT stream to clock its capture. This is a device-specific `IN_NEEDS_OUT` quirk and must **not** be copied to the Mbox 2 without evidence. The Mbox 2 has a separate AsyncWrite playback endpoint and explicit feedback endpoint; its own original transport remains the authority.

#### Mbox 2 implication: vendor-specific interface descriptors as a firmware fallback

The Mbox 2 currently advertises Audio Control interface 1 and Audio Streaming interfaces 2–5 as class `0x01`; these are the interfaces to which modern macOS attaches `usbaudiod`. Interface 6 is already vendor-specific (`0xFF`). The Line 6 reference raises a focused firmware hypothesis: preserve the Mbox 2's existing endpoint addresses, alternate settings, packed-S24BE wire protocol and vendor control protocol, but change the audio interface class/subclass/protocol descriptors to vendor-specific values. If Apple's matching rules are driven by the interface class as expected, this could prevent the built-in USB Audio driver from attaching, allow an ordinary user-space daemon to own the endpoints, and remove the need for a codeless dext solely to inhibit that class driver. The HAL plug-in could then publish the device, as the Line 6 project does.

This is potentially a smaller firmware change than converting the device to a complete standards-compliant UAC1 function, and it avoids the historical AppleUSBAudio little-endian PCM interpretation risk by letting our own engine consume the known S24BE format. It is **not yet proven** that changing only the interface class fields is sufficient: modern `usbaudiod` may have additional VID/PID matching, descriptor parsers may expect the current class-specific descriptor tree, and the TUSB3200C firmware/EEPROM implementation and recovery path remain unverified. A reclassified device would no longer appear as a generic USB audio device; the custom daemon and HAL plug-in would be required.

Historical AppleUSBAudio 273.4.1 `Info.plist` gives supporting evidence for class-based matching: its general control-interface personality matches `IOUSBInterface` with `bInterfaceClass=1` and `bInterfaceSubClass=1`, while its streaming personality matches class 1/subclass 2. A vendor-specific interface class would not match those historical personalities. This is not proof of modern `usbaudiod` matching; it may use additional VID/PID or descriptor rules. Treat the old personality as historical evidence only.

This is a small fallback feasibility path only. It does not change the primary ordinary-access investigation, and it authorises no EEPROM access or firmware write. Before considering implementation, establish from source and descriptor matching evidence that class reclassification prevents `usbaudiod` binding, and establish a verified full-size Mbox 2 firmware backup/restore/recovery path. The Line 6 source itself is an independent community project; its vendor-specific protocol and POD X3-specific OUT-clock requirement are not Mbox 2 protocol instructions.

References:
- Community project and explicit no-DriverKit / input-only status: https://github.com/pbannykh/line6-coreaudio
- Architecture: https://github.com/pbannykh/line6-coreaudio/blob/main/docs/ARCHITECTURE.md
- USB protocol and vendor-specific device class: https://github.com/pbannykh/line6-coreaudio/blob/main/docs/PROTOCOL.md
- Line 6 HAL implementation: https://github.com/pbannykh/line6-coreaudio/blob/main/plugin/Line6HAL.c
- Line 6 daemon USB implementation: https://github.com/pbannykh/line6-coreaudio/blob/main/daemon/src/usb.rs
- libusb macOS ordinary interface open: https://github.com/libusb/libusb/blob/c7be61aac7ffab55b036bc93e2c27ea52a224d9e/libusb/os/darwin_usb.c
- Historical AppleUSBAudio class/subclass personalities: https://github.com/nickdowell/AppleUSBAudio-273.4.1/blob/62fcb03e2c2ea5c5335b4b488d897d8f7a5ca020/Info.plist

The playback ring has a single serialized writer contract. The regression tests prove sequential overlapping WriteMix calls overwrite the same absolute sample-time positions, and older writes cannot replace newer samples. They do not prove concurrent writers are serialized by every Core Audio host configuration. Confirm the callback concurrency model before enabling multiple simultaneous writers; if necessary, add a nonblocking multi-writer arbitration design rather than a mutex or spin-wait.

Apple references:
- `DoIOOperation` is marked nonblocking and receives `AudioServerPlugInIOCycleInfo`: https://developer.apple.com/documentation/coreaudio/audioserverplugindriverinterface/doiooperation
- `WriteMix` is the required output operation and `ReadInput` is the required input operation: https://github.com/phracker/MacOSX-SDKs/blob/master/MacOSX10.11.sdk/System/Library/Frameworks/CoreAudio.framework/Versions/A/Headers/AudioServerPlugIn.h

## Lifecycle and device timeline

The plug-in should publish one device object, one four-channel input stream, and one two-channel output stream. The initial supported nominal rates are 44.1 and 48 kHz.

- `Initialize`: establish plug-in state and publish known objects; do not open Mbox USB interfaces.
- `StartIO` / `StopIO`: maintain a client-aware running count and publish a lightweight streaming-request flag. Do not perform lengthy USB startup or wait for the engine from a real-time callback.
- `WillDoIOOperation`: advertise only the input and output operations actually implemented.
- `DoIOOperation`: call the prevalidated bridge helpers only.
- `GetZeroTimeStamp`: provide a coherent sample-time/host-time mapping. The version-2 transport carries a seqlock-protected tuple of clock generation, absolute hardware sample time, and host absolute-time ticks. `transport_clock.h` provides a bounded three-attempt reader and a single-writer publisher. The sequence protocol uses a release fence after publishing the odd marker and an acquire fence before the reader's final sequence check; these are required to prevent mixed snapshots on weakly ordered CPUs such as Apple Silicon. A concurrent 500,000-update stress test and the full 27-test protocol suite pass. The IOUSBHost transport obtains the controller microframe number and associated host absolute time, converts the microframe count to the USB frame number, and derives a frame-boundary host-time candidate using the Mach timebase. A tested scheduler helper projects that time to the future first frame of a scheduled isochronous request and associates it with the engine's absolute sample cursor. Subsequent frame anchors advance by the expected sample count for each USB frame, not by transferred bytes, so short packets do not compress sample time. Apple defines each transaction's `timeStamp` as its observed completion time and warns that interrupt latency/system load may give several transactions the same timestamp; it is retained for diagnostics, not used as a frame-boundary clock. The live USB engine still needs to maintain the sample cursor and publish coherent pairs into the ABI; until then this is a clock-anchor foundation, not a working HAL clock.
- Configuration changes affecting stream structure or IO must go through the host's request/perform configuration-change lifecycle.

The USB engine's hardware clock must ultimately be the authority for the device timeline. A free-running host clock that is not disciplined against Mbox USB sample progress can drift. The version-2 ABI's sample/host-time tuple is groundwork, not yet a complete zero-timestamp implementation.

### Potential TUSB3200 clock-rate measurement

The TI TUSB3200 manual documents a 16-bit free-running capture counter driven by a selectable codec master-clock output (`MCLKO` or `MCLKO2`). On each USB Start-of-Frame (SOF), the current counter value is latched into a capture register and remains valid until the next SOF; the MCU can read the latched value.

This is a **clock-rate measurement**, not an absolute sample-position counter. If the firmware exposes successive SOF-latched values, the engine may be able to derive the number of master-clock cycles per USB frame (using a modular 16-bit delta) and estimate/discipline the audio sample rate or feedback value, provided the selected master-clock-to-sample-rate ratio is known. For example, a 12.288-MHz master clock produces about 12,288 counts per 1-ms frame; the exact value depends on the configured MCLK multiplier and selected output. The counter alone does not supply the absolute `hardware_sample_time` required by ABI v2.

This is a hardware capability documented by TI, **not yet a host-accessible Mbox 2 feature**. The original firmware's exposure of the register is unknown, and it is not established that the counter measures an external S/PDIF clock. Do not invent a vendor request or poll it repeatedly. The absolute sample position should continue to come from completed isochronous sample counts; an exposed TUSB3200 counter could be an additional clock-rate/feedback reference.

Reference: TI TUSB3200 USB Streaming Controller manual, section 2.2.8.2, "Capture Counter and Register": https://media.digikey.com/pdf/Data%20Sheets/Texas%20Instruments%20PDFs/TUSB3200_Man.pdf

### External USB Audio clock-profile reference (M-Audio Audiophile USB)

The M-Audio Audiophile USB is a useful protocol/clock architecture comparison, not a drop-in implementation. Linux's device documentation records that its 24-bit/48-kHz mode can run four input channels plus two output channels when the digital input is enabled, or two input plus four output channels in the alternative profile. Its 24-bit stream format is reported as packed big-endian S24, and the digital input must have an active source when selected as the external clock. The sources reviewed here do not establish its exact controller revision, so this is not proof of the Mbox 2's specific silicon behaviour.

The Linux driver filters alternate settings according to a host-side `device_setup` profile: for 24-bit/48-kHz with digital input enabled it keeps alternate setting 2; without digital input it keeps alternate setting 3. The documentation explains that these profiles correspond to asynchronous versus synchronous capture modes. This closely resembles the Mbox 2's two capture interfaces, which offer asynchronous alt 2 and synchronous alt 3, with the original Digidesign driver selecting between them according to its clock-source preference.

Together with TI's documented TUSB3200 clock/DMA capabilities and the Mbox 2's own endpoint descriptors, this is evidence that the required full-speed 4-in/2-out 24-bit/48-kHz bandwidth and coordinated external-clock alternate-setting profile are technically plausible. It reinforces two design requirements for the Mbox 2 engine:

1. Expose an explicit user-facing clock source choice (Internal / S/PDIF) rather than relying on the host class driver to infer the clock topology.
2. Apply the matching alternate settings to both capture interfaces as one coordinated configuration change before starting the streams.

The Mbox 2's S/PDIF output mirrors its analogue outputs, so it does not add another two playback channels to the 4-in/2-out bandwidth calculation. The Mbox 2's three normal PCM data endpoints are each stereo; at 24-bit/48-kHz, a 49-sample full-speed packet is 294 bytes per endpoint, or 882 bytes total per 1-ms frame. The preserved Mbox 2 descriptors advertise 296-byte maximum packets, leaving small packet headroom.

Important limitation: the Audiophile USB used a vendor driver/control panel on Mac OS X in its original release, and the Linux class driver applies device-specific profile filtering. This comparison does not prove that Apple's generic USB Audio driver can handle the Mbox 2's descriptor/clock model. It does show why the Mbox 2's original host driver had to choose the clock profile explicitly.

The historical AppleUSBAudio 273.4.1 source adds a second compatibility concern. In `AppleUSBAudioStream::addAvailableFormats`, the generic PCM path sets `fByteOrder` to `kIOAudioStreamByteOrderLittleEndian` after reading the Type-I format descriptor. There is no corresponding S24BE PCM override in that path. The old implementation therefore appears to interpret the Mbox 2's packed S24BE samples as little-endian PCM, unlike the original Digidesign driver, which explicitly converts S24BE. The source's big-endian assignment is in an AC-3 branch that is skipped before it can be used; it is not a general big-endian PCM path.

This is historical Apple code, not proof of the current `usbaudiod` implementation. It does mean we must not assume that merely presenting the existing UAC1 descriptors will make Apple's built-in driver deliver correct 24-bit samples. A class-driver route needs either a TUSB3200C capture byte-order mode that matches Apple's PCM interpretation or a supported firmware-side conversion. The TUSB3200A Mini project's BYOR capture limitation makes this a real feasibility gate, not a cosmetic descriptor issue.

### Historical Apple USB Audio ownership behaviour

The published AppleUSBAudio 273.4.1 source provides a useful, but not current-version, warning for the cooperative-open experiment. Its `AppleUSBAudioDevice::message` handler responds to `kIOMessageServiceIsTerminated` and `kIOMessageServiceIsRequestingClose`; it does **not** handle `kIOMessageServiceIsAttemptingOpen`. The same driver opens its control and stream interfaces through ordinary `open(this)` calls. In that historical implementation, an ordinary competing open notification therefore does not cause a voluntary release; the close path is associated with the seize/requesting-close message.

This is not proof of the current macOS `usbaudiod` implementation's behaviour: it is a newer user-space owner and its source is not available here. It does, however, lower the prior probability that an ordinary-open notification alone will release the interfaces. The app's cooperative diagnostic remains worth one bounded test because it is non-seizing and directly measures the current owner, but a missing `WasClosed` event must be treated as a meaningful negative result. Do not escalate automatically to seize. The separately approved no-match configuration handoff remains the next state-changing diagnostic path if ordinary access fails.

Reference (Apple-published source mirror): https://github.com/nickdowell/AppleUSBAudio-273.4.1/blob/master/AppleUSBAudioDevice.cpp

References:
- Linux kernel, Audiophile USB capabilities, big-endian 24-bit formats and external-clock requirements: https://docs.kernel.org/sound/cards/audiophile-usb.html
- Linux kernel, `audiophile_skip_setting_quirk` and alternate-setting filtering: https://github.com/torvalds/linux/blob/204d9a62039b78714199e4e77b03d07618af1f3e/sound/usb/quirks.c
- Sound On Sound, M-Audio Audiophile USB on Mac OS X with its supplied driver/control panel: https://www.soundonsound.com/reviews/m-audio-audiophile-usb

## Sandbox and shared-memory ownership

Apple's AudioServerPlugIn documentation is explicit: the plug-in runs in a sandboxed host, must not call the client HAL API, and must declare any Mach services it needs in `AudioServerPlugIn_MachServices` in its bundle Info.plist.

The existing transport ABI, ring structures and offsets remain independent of the operating-system mapping mechanism. The current POSIX shared-memory attachment proposal is not yet validated for the `coreaudiod` sandbox: macOS sandbox documentation describes POSIX shared memory as restricted and generally requiring an application-group entitlement for sandboxed processes. We must not assume the plug-in can open an arbitrary named `shm_open` object.

**Preferred I1 prototype:** engine-owned Mach VM region plus Mach memory-entry transfer over a declared XPC/Mach service.

1. The ordinary user-space engine/LaunchAgent owns region allocation, initialization, generation and final teardown.
2. The engine allocates a page-aligned region and creates a Mach memory-entry handle for it.
3. The plug-in connects to the engine's named Mach service, declared in `AudioServerPlugIn_MachServices`.
4. The engine passes the memory-entry send right, ABI version, region byte count, generation and session identity over XPC/Mach IPC.
5. The plug-in maps the received memory entry and validates the existing ABI outside the real-time callback.
6. The plug-in acknowledges attachment; the engine publishes audio only after this succeeds.
7. On stop/reload, the plug-in stops IO, unmaps and acknowledges teardown before the engine releases the backing allocation.

Apple documents `mach_make_memory_entry_64` and `mach_vm_map` for creating and mapping memory entries. XPC provides `xpc_connection_create_mach_service` and `xpc_dictionary_set_mach_send` for connecting to a launchd-advertised service and transferring a Mach send right. This is the preferred *memory-transfer mechanism* to prototype only if the plug-in can reach the service from its actual bootstrap namespace. It does not yet establish a viable production service deployment under our no-privileged-helper constraint.

**Additional bootstrap-namespace gate:** a third-party AudioServerPlugIn investigation reports that its plug-in host (`coreaudiod`) used the global/system bootstrap namespace while its LaunchAgent registered the Mach service in the per-user namespace. The plug-in could not resolve that service; the reported workaround was a system LaunchDaemon. Apple's QA1811 allowlist authorizes named service lookups but does not, by itself, establish cross-namespace visibility. This is directly relevant to our intended per-user engine service.

Open gates: verify the actual modern host process and bootstrap namespace on the target macOS version; determine whether `AudioServerPlugIn_MachServices` plus a per-user LaunchAgent is sufficient in that environment; prove writable shared mapping with the exact memory-entry flags; verify cross-UID mapping and safe teardown. The older report is not definitive for current macOS, but it is strong enough to block the per-user XPC design pending a host-context test. A system LaunchDaemon would require privileged installation and is excluded by the project's no-privileged-helper rule; do not add one implicitly. If a global service is mandatory, pause this IPC route and investigate a non-privileged alternative or native Apple USB/CoreAudio transport instead.

POSIX shared memory remains a fallback candidate, not a validated production design. Matt Housley's Eleven Rack implementation demonstrates an engine-created POSIX shared-memory ring and plug-in attachment, but its mode 0666 must not be copied without review because it grants broad local access. Our same-user POSIX mapping tests do not prove cross-UID `coreaudiod` sandbox access.

The real-time callback must never call `shm_open`, `ftruncate`, `mmap`, `munmap`, `shm_unlink`, XPC or Mach IPC. All attach, map, validate, detach and teardown work happens outside IO callbacks. The callback retains only validated pointers and performs bounded ring operations.

References:
- Apple QA1811, sandbox and Mach-service declaration: https://developer.apple.com/library/archive/qa/qa1811/_index.html
- Apple Mach memory entry: https://developer.apple.com/documentation/kernel/1585405-mach_make_memory_entry_64
- Apple Mach VM mapping: https://developer.apple.com/documentation/kernel/1402481-mach_vm_map
- Apple XPC Mach service: https://developer.apple.com/documentation/xpc/xpc_connection_create_mach_service%28_%3A_%3A_%3A%29
- Apple XPC Mach send right: https://developer.apple.com/documentation/xpc/xpc_dictionary_set_mach_send%28_%3A_%3A_%3A%29
- macOS sandbox POSIX shared-memory restrictions: https://www.boost.org/doc/libs/latest/doc/html/interprocess/acknowledgements_notes.html
- Matt Housley engine/plug-in shared ring: https://github.com/Matt-Housley/eleven-rack-driver/blob/719fe18ea88857a1ef06f63190d6d9d762ae6f62/ElevenRackBridge/ERAudioRing.h
- Matt Housley HAL plugin: https://github.com/Matt-Housley/eleven-rack-driver/blob/719fe18ea88857a1ef06f63190d6d9d762ae6f62/ElevenRackAudioPlugin/ElevenRackAudioPlugin.cpp

This is a design candidate, not yet implemented. The cross-process tests currently prove same-user POSIX shared-memory attachment; they do not prove the Mach-service bootstrap lookup, memory-entry transfer, or mapping from the sandboxed `coreaudiod` process.

## Critical Apple USB class-driver inhibition requirement

Apple's TN3190 states that when a USB audio device uses a custom AudioServerPlugIn **without a driver extension**, the developer must provide and install a codeless DriverKit extension to inhibit the built-in Apple USB Audio class driver. The required `InhibitAudioClassDriver=true` property is merged onto the `IOUSBHostDevice` service by Apple's `AppleUSBMergeNub` matching mechanism.

This is a real architecture gate for the Mbox 2 because macOS currently has `usbaudiod` owning its audio interfaces. Applicability must still be confirmed against the Mbox 2's exact descriptors and the target macOS release, but we cannot assume that installing an AudioServerPlugIn alone will stop the existing class driver from claiming the interfaces.

Apple also clarifies that a codeless dext is not literally an empty plist: it contains a minimal executable subclass of a DriverKit class. DriverKit extensions require Apple-granted DriverKit entitlements; the containing app needs the System Extension installation entitlement, and system-extension distribution requires a matching Team ID plus Mac App Store distribution or notarization.

References:
- Apple TN3190, `InhibitAudioClassDriver`: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations
- Apple DriverKit entitlement request and provisioning: https://developer.apple.com/documentation/driverkit/requesting-entitlements-for-driverkit-development
- Apple codeless dext requirements: https://developer.apple.com/documentation/systemextensions/implementing-drivers-system-extensions-and-kexts
- Apple system-extension signing/distribution requirements: https://developer.apple.com/documentation/systemextensions

This codeless-dext requirement conflicts with the current Mbox 2 project constraints: no DriverKit extension and no paid Developer ID / notarization route at this stage. It is therefore **not** being adopted as the plan.

The non-DriverKit path remains conditional on proving one of these runtime approaches:
1. The ordinary, non-seizing open notification causes `usbaudiod` to voluntarily close an idle interface, after which the user-space engine can open and retain it.
2. The already-approved no-match configuration handoff can unmatch the built-in interface services for the active session, after which the engine can open and retain the interfaces. This is more disruptive and remains a fallback experiment, not the preferred path.

If neither runtime approach works reliably, then a pure AudioServerPlugIn plus user-space USB engine may be blocked under the present constraints. We must report that honestly rather than silently introducing a codeless dext or another excluded mechanism.


The 27-test suite now also covers `usb_packet_ring_adapter.h`: it validates the per-frame AdaptiveRead completion-to-capture-ring path, partial sample-frame zero-fill, errored-frame timeline preservation, whole-request capacity preflight, and packed playback packet assembly. The remaining live integration is to translate the Swift IOUSBHost completion result into this small C completion descriptor and call the adapter from the serialized USB worker.

## 2026-12-25 follow-up: modern HAL host and Box publication gate

A current implementation must not assume that the AudioServerPlugIn code executes inside `coreaudiod`. Reports from Apple Silicon systems describe third-party plug-ins being hosted out of process by Apple's `com.apple.audio.Core-Audio-Driver-Service.helper` XPC service. This is consistent with modern crash reports showing the Core Audio Driver service as a separate process responsible to `coreaudiod`. Treat the exact executable and bootstrap namespace as OS-version-dependent facts to measure, not assumptions inherited from older Intel-era examples.

This changes the IPC validation target: the same-user LaunchAgent/XPC harness is only a primitive test. The real client is the process hosting the plug-in, which may run under the reserved `_coreaudiod` identity and a system bootstrap context. `AudioServerPlugIn_MachServices` is still required for named Mach-service lookup, but it does not make a per-user service globally visible. Do not add a LaunchDaemon or privileged helper to bridge this gap. The current host's process identity and service namespace must be established before choosing the IPC endpoint.

### Box-first enumeration milestone

Recent third-party implementation guidance for macOS 14–26 reports that a plug-in which publishes a device but omits its Box object may load successfully while the device never appears in system audio tools. Apple's public Core Audio API exposes the corresponding object model through `kAudioPlugInPropertyBoxList`, `kAudioPlugInPropertyTranslateUIDToBox`, and the Box properties; this is therefore a concrete item for the first HAL skeleton, not an optional cosmetic object.

The minimal fake-transport HAL milestone must publish and validate this hierarchy:

1. Plug-in object reports its Box list and stable Box UID translation.
2. The Box is acquired/enabled and reports the Mbox 2 device in its device list.
3. The plug-in reports the same device in its device list and translates the stable device UID.
4. The device publishes the intended input and output streams with fixed, honest capability properties.
5. Enumeration is tested through the real system host and Audio MIDI Setup / Core Audio enumeration, not only by calling the driver vtable in-process.

The first prototype should keep object publication independent of the USB engine. It can use deterministic fake transport for I/O tests and represent hardware availability separately from the fact that the virtual device object is registered. Engine IPC attachment is a later milestone. This lets us isolate the Box/driver object-model gate from the separate shared-memory/bootstrap gate.

Sources:
- Apple, Creating an Audio Server Driver Plug-in: https://developer.apple.com/documentation/coreaudio/creating-an-audio-server-driver-plug-in
- Apple, `kAudioPlugInPropertyBoxList`: https://developer.apple.com/documentation/coreaudio/kaudiopluginpropertyboxlist
- Apple, `kAudioPlugInPropertyDeviceList`: https://developer.apple.com/documentation/coreaudio/kaudiopluginpropertydevicelist
- Apple Silicon host-process report: https://www.mail-archive.com/coreaudio-api%40lists.apple.com/msg01796.html
- Recent macOS 14–26 Box enumeration guidance (third-party; verify on target macOS): https://agents.stackoverflow.com/tils/9a53a2f4-483b-4e90-b7aa-62fe4415f3a9?sort=trust&tag=hal

No change to project constraints: no DriverKit, no privileged LaunchDaemon/helper, no SIP change, and no hardware access is authorised by this design note.


## 2026-12-25 correction: physical device enumeration versus HAL stream publication

The current user observation is that the **physical Digidesign Mbox 2 already appears in Audio MIDI Setup but reports zero audio channels/streams**. This is not the same problem as a custom AudioServerPlugIn failing to enumerate its own virtual device. Do not spend the immediate work phase trying to make the physical device appear or assume that its missing channels are caused by a missing Box object.

Source inspection of the pinned MboxDIY commit `0d34c7b883e0ecb6caa07e8a72902b5866c594e4` provides a concrete comparison:
- MboxDIY defines two stream object IDs: one input and one output.
- Its `device_streams()` function explicitly returns those IDs for global/input/output scopes.
- `kAudioDevicePropertyStreams` and `kAudioObjectPropertyOwnedObjects` return the stream IDs and byte counts.
- Each stream answers class, owner, name, active state, direction, terminal type, starting channel, latency, and virtual/physical format properties.
- The input and output stream each advertise two channels at 48 kHz.
- MboxDIY's `kAudioPlugInPropertyBoxList` returns an empty list, despite its reported 2-in/2-out virtual device. This contradicts the blanket claim that a Box object is necessarily required for every AudioServerPlugIn device to expose streams. Treat the recent macOS 14–26 Box guidance as a version-specific hypothesis, not a project blocker.

This is evidence that MboxDIY's **own virtual HAL device** can publish 2-in/2-out independently of successful physical USB streaming. It does not prove that Apple's physical USB audio device can be made to publish streams while `usbaudiod` owns its interfaces, and it does not provide the required four capture channels.

Revised immediate investigation:
1. Keep the existing physical Mbox Audio/MIDI entry as a known-good enumeration baseline.
2. Identify exactly which Core Audio object owns that entry and query its stream-list and channel-configuration properties; compare the zero-stream state with the MboxDIY virtual device.
3. Map the physical device's missing streams back to the Apple USB audio service's interface/alternate-setting readiness and ownership state. Avoid repeating generic device-inventory checks already completed.
4. Use MboxDIY's stream-object property implementation as a reference for our own HAL's independent virtual device publication, while retaining the required 4-in/2-out target and separating virtual publication from USB transport health.
5. Keep Box publication as a compatibility experiment only if the target macOS host demonstrably requires it; do not let it displace the known zero-channel physical-device problem.

The distinction between the Apple-created physical device and the MboxDIY-created virtual device must be explicit in future progress reports. No hardware was accessed for this source review.
