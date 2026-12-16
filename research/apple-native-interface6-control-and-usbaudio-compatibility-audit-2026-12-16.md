# Apple-native interface-6 control path and built-in USB Audio compatibility audit

**Date:** 16 December 2026  
**Target:** Standard Digidesign Mbox 2, VID `0x0dba`, PID `0x3000`, revision `0x0138`  
**Method:** Apple documentation review and static reconciliation of existing project evidence. No hardware was attached or contacted for this pass. No USB request, endpoint transfer, configuration change, reset, alternate-setting change, stream start, firmware write, or driver ownership change was performed.

## Executive conclusion

The strongest remaining route within the project's security and ownership constraints is a split architecture:

1. Let Apple's built-in USB Audio class driver own and operate the Mbox audio interfaces.
2. If needed, use a normal user-space process to access only the unowned vendor-specific interface 6 for Mbox-specific control.
3. Publish and validate the actual audio formats through public Core Audio APIs, not legacy IOAudioFamily registry objects.

This is a credible route, but not yet a proven working route. The interface-6 app API and standard EP0 reads are already proven on the target hardware. A device-recipient vendor request through that interface object is technically exposed by Apple's API, but Apple does not document safe concurrent EP0 arbitration with AppleUSBAudio. The prior failed Mbox handshake poll remains a stop condition; this report does not authorise repeating it.

The most important new diagnosis is that Apple itself documents an ADC1 clock-model ambiguity: its USB Audio driver infers relationships between streams using their advertised sample-rate lists and endpoint synchronization types, and Apple says that inference is not always possible. This is directly relevant to a multi-stream full-speed Mbox 2. The captured descriptor summary does not preserve the endpoint synchronization/usage bits or the complete AudioControl entity graph, so the decisive static conformance audit cannot yet be completed.

## 1. What Apple actually permits for interface 6

### 1.1 App-process IOUSBHost is a real supported API

Apple describes IOUSBHost as a host-mode user-space framework for applications that communicate with custom and non-class-compliant USB devices. `IOUSBHostInterface` represents an interface service and inherits from `IOUSBHostObject`.

The documented initialiser accepts an `IOUSBHostDevice` or `IOUSBHostInterface` service. It establishes exclusive ownership of the specific `io_service_t`; it returns nil if the corresponding kernel device/interface service is already open for exclusive access. When finished, the client must call `destroy()`.

This is narrower than taking over the entire USB device. It is consistent with the existing hardware result:

- Interface 6 was found by VID, PID and interface number.
- An `IOUSBHostInterface` object was created with `IOUSBHostObjectInitOptionsNone`.
- It was destroyed and released cleanly.
- Interfaces 1–5 were separately observed under Apple's `usbaudiod` ownership; interface 6 had no listed owner in the saved IORegistry snapshot.

The existing test proves an ordinary interface-6 session can be opened on the target Mac. It does not prove that interface 6 will always remain unowned, or that a vendor request can safely run while AppleUSBAudio is active.

### 1.2 Device requests through the interface object use EP0

`IOUSBHostObject` exposes `sendDeviceRequest` and data-bearing variants. Apple's documentation says these methods send synchronously on the device's default control endpoint (EP0), and wait for completion or timeout. Because `IOUSBHostInterface` inherits from `IOUSBHostObject`, the already-tested interface-6 object can issue a device request.

The 19 November hardware test already did exactly this for standard, read-only GET_DESCRIPTOR requests. It successfully returned the 18-byte device descriptor and the complete 646-byte configuration descriptor through the interface-6 object.

That proves the API route is real, rather than merely theoretical. However:

- EP0 is a device-wide control endpoint, not a private control endpoint belonging to interface 6.
- The USB request's recipient field determines whether the request addresses the device, an interface, or an endpoint.
- The Mbox boot handshake is a vendor/device-recipient request, so it addresses the device even though the app obtains its IOUSBHost object from interface 6.
- Apple documents the API mechanics, but does not promise arbitration between an app's EP0 request and AppleUSBAudio's own class-specific control traffic.

Therefore the route is technically plausible but the concurrency question is unresolved. Do not infer that interface-scoped object ownership makes device-recipient EP0 traffic private to interface 6.

### 1.3 Keep device capture and seizure out of the design

Apple's IOUSBHost initialisation options explicitly distinguish ordinary access from device capture/seizure options. The project must continue using `IOUSBHostObjectInitOptionsNone` only.

Do not use:

- `IOUSBHostObjectInitOptionsDeviceCapture`;
- `IOUSBHostObjectInitOptionsDeviceSeize`;
- a device-level `IOUSBHostDevice` session as a shortcut;
- `USBDeviceOpenSeize` or interface seize;
- configuration changes, resets, alternate-setting changes, or termination of Apple services.

Apple describes `IOUSBHostDevice` as the object for managing device state, including configuration and reset, and notes that maintaining it can prevent other drivers from changing device state. That is precisely why it is not the appropriate helper object for this coexistence experiment.

### 1.4 Entitlements

Apple documents `com.apple.security.device.usb` as the USB hardware entitlement for a **sandboxed** app using USB device-access APIs. Apple's separate `com.apple.vm.device-access` entitlement is for USB device capture by a virtual machine; it is not the ordinary interface-6 path and must not be added as a capture workaround.

The existing ordinary interface-6 access test already succeeded in the project's actual app environment. No new entitlement or paid developer membership is established as a prerequisite by this research. If the app is later sandboxed, verify the USB hardware entitlement for that target; do not confuse it with device capture.

## 2. Mbox-specific control request: what is known and what remains unsafe

The original Mavericks driver's `FirmwareHandshake(false)` routine is statically reconstructed as:

| Field | Value |
|---|---:|
| `bmRequestType` | `0xC0` |
| `bRequest` | `0x85` |
| `wValue` | Boolean argument + 1 (1 for false) |
| `wIndex` | `0x0001` |
| `wLength` | `1` |
| Retry condition | Response byte `0x01` |
| Delay | 300 ms |
| Retry limit | Up to 30 retries after the first request |

The routine returns void. A response other than `0x01` ends the retry loop, but the disassembly alone does not establish that every such response is an affirmative READY state.

Linux's Mbox quirk uses the same request-type/request-code pair but a different tuple: `wValue=1`, `wIndex=0`, `wLength=18`; it interprets response byte `0x02` as ready and `0x01` as loading, then performs further operations including a configuration reset. These are related-looking but distinct protocol exchanges. Do not merge them or port the Linux sequence to macOS.

The modern Mac previously returned `0x01` on the one-byte request. A later bounded retry stopped with `kIOReturnNoDevice`, zero bytes transferred and a changed USB session identity. The cause was not established. This is a hard stop condition for further live polling until a new, separately approved safety plan exists.

### Safe static conclusion

The next implementation design may prepare a request description and validation logic offline, but it must not send the vendor request automatically. Before any future live request, the team must first establish whether the previous session-identity change was a device re-enumeration, a user-client/session invalidation, or another host-side event, and must define a single-attempt stop condition. No polling loop, reset, or configuration operation should be part of the first experiment.

## 3. Can Apple's built-in USB Audio driver carry the Mbox audio?

### 3.1 Format support is not the blocker by itself

Apple TN3190 explicitly lists Type-I PCM as a supported USB Audio format. The Mbox's saved AudioStreaming descriptor analysis reports Type-I PCM, two channels, three-byte subframes and 24-bit samples, advertising a continuous 8–48 kHz range.

That means the format family and packed 24-bit sample width are not inherently outside Apple's documented USB Audio support. It is not evidence that the current Mbox descriptor graph is accepted or that Apple publishes four capture channels. The device must still pass descriptor parsing, clock inference, class-control setup and stream publication.

### 3.2 ADC1 clock inference is a serious candidate cause

Apple TN3190 specifically warns that ADC1 does not robustly describe how clocks are shared between audio streams. Clock information is embedded in each stream's Format Type descriptor and programmed using that stream's data endpoint. Apple's driver attempts to infer the clocking model from the sample-rate lists and endpoint synchronization types, but Apple says the intended architecture cannot always be deduced.

This matters to the Mbox because its default PCM profile has three separate data streams:

| Interface / alternate | Endpoint | Direction | Max packet | Existing interpretation |
|---|---|---|---:|---|
| 2 / 3 | `0x03` | OUT | 296 bytes | Stereo playback |
| 2 / 3 | `0x83` | IN | 3 bytes | Likely feedback; exact descriptor usage bits not preserved |
| 4 / 3 | `0x85` | IN | 296 bytes | Stereo capture pair |
| 5 / 3 | `0x86` | IN | 296 bytes | Second stereo capture pair |

The original driver's default path therefore has one stereo playback endpoint and two stereo capture endpoints, plus the small feedback endpoint. The user's target is 2-out/4-in, with S/PDIF inputs on the digital pair.

At 48 kHz, packed stereo 24-bit PCM averages 288 bytes per millisecond per data stream. A 296-byte maximum packet is consistent with accommodating the occasional 49-frame full-speed packet. The 3-byte feedback endpoint is consistent with the size Apple documents for explicit feedback at full speed, but packet size alone does not prove its endpoint usage or synchronization attributes.

**Key unresolved test:** compare the synchronization and usage bits for endpoints 0x03, 0x83, 0x85 and 0x86, then compare each stream's exact rate list and Format Type descriptor. This will show whether the Mbox's playback/feedback and two capture streams describe a coherent shared-clock model that Apple's ADC1 inference can understand.

### 3.3 The raw descriptor is the missing input

The complete 646-byte configuration descriptor was captured on hardware and parsed offline. The repository retains the interface/alternate/endpoint summary and PCM-format summary, but the original raw bytes were saved only as `/tmp/mbox2_configuration_descriptor.bin` on the development Mac and are not committed.

The retained summary does not include enough byte-level detail to complete a conformance audit. In particular it does not preserve:

- each standard isochronous endpoint's full `bmAttributes` value (synchronization type and usage type);
- each endpoint's `bInterval`;
- the complete class-specific AudioControl entity graph and entity IDs;
- each AudioStreaming interface's `bTerminalLink`;
- the exact class-specific Format Type descriptor bytes and rate encoding.

Do not invent these values from endpoint addresses or packet sizes. The static audit is blocked until the raw descriptor is recovered from the Mac or captured again later using the already-proven standard, read-only GET_DESCRIPTOR operation.

### 3.4 AudioControl entity compatibility also needs checking

Apple TN3190 documents support for terminals, Feature Unit mute/volume controls, and Selector Units. Apple does not manipulate Mixer Units. Processing Units, Extension Units and Effect Units in an active path remain at their default state and should be disabled.

The Mbox AudioControl graph must therefore be traversed from every capture/playback terminal to confirm:

- every entity ID reference resolves;
- each AudioStreaming `bTerminalLink` names the intended terminal;
- channel counts and channel cluster references are consistent;
- no unsupported Processing, Extension or Effect Unit is required to be enabled for normal audio;
- any Mixer Unit can remain in its default state without breaking the intended signal path.

The current text-only descriptor summary is not enough to make those checks.

## 4. Core Audio diagnostics: a useful improvement made

The existing read-only Core Audio inventory queried device streams, current physical/virtual formats, sample rates and channel counts. It did not query each stream's **available** physical and virtual format arrays.

That omission matters: Apple's Core Audio API exposes `kAudioStreamPropertyAvailablePhysicalFormats` as an array of `AudioStreamRangedDescription` values. Each entry provides the actual available ASBD plus its sample-rate range. This is the direct public API evidence needed to determine whether Apple has published a packed 24-bit physical stream, even when no format is currently selected.

The inventory source has now been updated to print:

- current physical and virtual formats;
- available physical formats;
- available virtual formats;
- each available format's channel count, bit depth, format ID, bytes per frame, flags and sample-rate range.

This remains read-only. It does not create/start an IOProc, change formats, change rates, open USB interfaces, or send USB requests.

The update is committed on `mbox2-matt-integration` as commit `4512fd70fa4c09fd9fb68078343f388f452e21ff`. GitHub Actions run 23 for the Core Audio read-only inventory build completed successfully, and the Mbox 2 descriptor audit workflow also passed for the same commit. This validates compilation on GitHub's macOS runner, not runtime behaviour on the user's Mac.

A limitation remains: if Core Audio publishes no stream objects at all, there is no per-stream available-format array to query. In that case the inventory still proves only that the class driver has not published streams, not why it failed.

## 5. Tahoe 26 and later: use Core Audio, not legacy IOAudioFamily registry services

Apple TN3190 says macOS Tahoe 26 and later no longer publish the legacy IOAudioFamily registry services `AppleUSBAudioEngine`, `AppleUSBAudioDevice` and `AppleUSBAudioStream`. The target host is newer than Tahoe 26.

Consequently, absence of those old IORegistry nodes is not evidence that AppleUSBAudio failed. Use public Core Audio AudioObject properties for device, stream, channel and format inventory. Keep USB registry inspection as a separate diagnostic for USB identity, interface matching and ownership. Do not try to reconstruct the old audio-engine inventory from removed IORegistry services.

## 6. Revised route and decision gates

### Gate A — static descriptor audit

**Blocked only by the missing raw 646-byte descriptor.** Recover it and parse all standard/class-specific descriptors, endpoint synchronization/usage bits, bInterval, entity graph and bTerminalLink values. Compare those fields to USB Audio 1.0 and Apple's TN3190 requirements.

### Gate B — Apple class-driver publication

Run the improved read-only Core Audio inventory on the Mac with the Mbox attached. The success criteria are not merely that Audio MIDI Setup lists the device. Require:

- one output stream with two channels;
- two input streams with two channels each (or equivalent four-channel input configuration);
- available physical formats that include 24-bit packed PCM at supported rates;
- device sample-rate information consistent across the streams;
- no unexplained missing stream or invalid format.

Do not set sample rates or start streaming as part of this inventory.

### Gate C — interface-6 control coexistence

Only after Gates A and B are understood, separately assess whether the original device-recipient request is necessary. If it is, prepare one explicitly approved, bounded test using ordinary interface-6 access only. Do not use a device-level capture/seize object. Do not run a retry loop. Stop immediately on any service/session identity change, no-device error, or unexpected transfer length. The EP0 concurrency uncertainty with AppleUSBAudio must be stated in the test record.

### Gate D — genuine audio validation

If Apple publishes the required formats, test playback and all four capture channels without changing the architecture. Confirm the digital S/PDIF input pair independently and verify actual 24-bit low-bit activity; a 24-bit ASBD alone does not prove that the lower eight bits contain real signal information.

### Failure boundary

If Apple continues to publish no usable streams after the descriptor graph and device state are known to be valid, a custom AudioServerPlugIn cannot simply take over interfaces 2/4/5 while AppleUSBAudio owns them. Apple says a custom AudioServerPlugIn without a dext must provide a codeless dext to inhibit AppleUSBAudio. That conflicts with the current no-dext/no-DriverKit/no-seize/no-eviction constraints.

At that point the no-dext custom audio-engine route is blocked. Firmware replacement that presents a genuinely class-compliant USB Audio device remains a separate alternative, but only after a safe recovery/backup method and genuine 24-bit four-input capability are proven. No firmware operation is authorised by this report.

## 7. Final assessment

| Question | Assessment |
|---|---|
| Can a normal app open interface 6 without seizing the device? | **Proven on hardware** |
| Can that interface object send standard device-recipient EP0 reads? | **Proven on hardware** |
| Does Apple expose device-recipient data-bearing requests through IOUSBHostObject? | **Documented** |
| Is concurrent vendor EP0 traffic with AppleUSBAudio guaranteed safe? | **Not documented; unresolved** |
| Does Apple support UAC1 Type-I packed PCM? | **Yes, documented** |
| Does Apple support the Mbox's exact descriptor graph and 2-out/4-in topology? | **Unproven; raw descriptor needed** |
| Is ADC1 clock inference a plausible reason for no streams? | **Yes; Apple's own TN3190 describes this limitation** |
| Can the current custom AudioServerPlugIn take over Apple-owned audio interfaces without a dext? | **No supported route identified; TN3190 requires a codeless dext to inhibit AppleUSBAudio** |
| Has the revised Core Audio inventory been run on hardware? | **No; source update only** |

## Apple references

- Apple TN3190 — USB Audio device design, ADC1 clock inference, endpoint synchronization/feedback, supported formats, entity support, Tahoe 26 changes and class-driver inhibition: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations
- IOUSBHost overview: https://developer.apple.com/documentation/iousbhost/
- IOUSBHostInterface: https://developer.apple.com/documentation/iousbhost/iousbhostinterface
- IOUSBHostObject: https://developer.apple.com/documentation/iousbhost/iousbhostobject
- IOUSBHostObject initialiser and exclusive-service semantics: https://developer.apple.com/documentation/iousbhost/iousbhostobject/initwithioservice%3Aoptions%3Aqueue%3Aerror%3Ainteresthandler%3A
- IOUSBHostObject data-bearing device request: https://developer.apple.com/documentation/iousbhost/iousbhostobject/senddevicerequest%3Adata%3Abytestransferred%3Acompletiontimeout%3Aerror%3A
- USB sandbox entitlement: https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.security.device.usb
- Core Audio available stream formats: https://developer.apple.com/documentation/coreaudio/audiohardwarestream/availablephysicalformats
- AudioStreamRangedDescription: https://developer.apple.com/documentation/coreaudio/audiostreamrangeddescription

## Project evidence used

- `research/usb-control-transfer-session-2026-11-19.md`
- `research/firmware-handshake.md`
- `research/standard-mbox2-default-alt3-endpoint-map-2026-12-15.md`
- `research/modern-macos-boot-reconstruction-gap-analysis-2026-12-16.md`
- `research/user-space-audioserverplugin-usb-ownership-architecture-gate-2026-12-16.md`
- `tools/mbox2-coreaudio-readonly-inventory.cpp`

No live hardware operation was performed or authorised for this report.
