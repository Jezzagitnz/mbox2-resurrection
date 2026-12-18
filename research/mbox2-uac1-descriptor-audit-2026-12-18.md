# Mbox 2 USB Audio Class descriptor audit and Apple parser comparison

**Date:** 18 December 2026  
**Status:** static descriptor/source analysis; no hardware access  
**Target:** standard Mbox 2, VID `0x0dba`, PID `0x3000`, revision `0x0138`

## Executive finding

The saved 646-byte configuration descriptor is recognisably a USB Audio Class 1.0 function. Its AudioControl header correctly lists four AudioStreaming interfaces (2, 3, 4 and 5), and each stream describes Type-I PCM, two channels, 24-bit samples in three-byte subframes, and a continuous 8–48 kHz range. The basic PCM format is supported by Apple's USB Audio driver according to TN3190.

The most important discrepancy is **clock/alternate-setting selection**:

- The original Digidesign driver selects alternate 3 on interfaces 2, 4 and 5 for its default Internal-clock profile.
- The original driver selects alternate 2 when its S/PDIF clock preference is selected.
- Apple's published legacy AppleUSBAudio source (273.4.1) chooses the first PCM alternate setting that supports its default rate when its preferred 16-bit formats are unavailable. Given this descriptor's ordering and 24-bit-only PCM, that algorithm selects alternate 2.
- The Mbox is ADC1 and has no Clock Source or Clock Selector entities. Apple's current TN3190 explicitly warns that ADC1 clock relationships are ambiguous and that its driver infers them from sample-rate lists and endpoint synchronization types.

This is a credible explanation for why Apple's generic driver may choose a stream mode different from the original driver's default. It is **not yet proof** of why the current macOS device object publishes zero streams. The exact current Apple implementation and the Mbox's runtime response remain unverified.

## 1. Source identity and reproducibility

Descriptor source:
- Repository: `Jezzagitnz/mbox2-resurrection`
- Branch: `driverkit-foundation`
- Path: `research/usb/mbox2_configuration_descriptor.bin`
- Size: 646 bytes
- Git blob: `8fb8634f839d4f8cf4fd82e1ca9acd994ef53baa`
- Recorded SHA-256: `516938b084725728180d926929a27802d3b327c3b308d6bcb314b38fd56c4827`

The descriptor was retrieved through GitHub and parsed offline. The decoded values below are from the complete descriptor, not an endpoint-only summary.

## 2. Configuration and interface map

Configuration descriptor:
- `wTotalLength = 646 (0x0286)`
- `bNumInterfaces = 7`
- `bConfigurationValue = 1`
- `bmAttributes = 0x80`
- `bMaxPower = 0xFA` (500 mA)

| Interface | Class / subclass / protocol | Alternate settings | Function |
|---:|---|---|---|
| 0 | `FE/01/00` | 0 | Application-specific / DFU-like interface; not decoded further |
| 1 | `01/01/00` | 0 | AudioControl |
| 2 | `01/02/00` | 0, 2, 3 | Stereo playback |
| 3 | `01/02/00` | 0, 2, 3, 6 | Alternate playback path; alt 6 is Type-II AC3 |
| 4 | `01/02/00` | 0, 2, 3 | First stereo capture pair |
| 5 | `01/02/00` | 0, 2, 3 | Second stereo capture pair |
| 6 | `FF/00/00` | 0 | Vendor-specific interface with interrupt/bulk endpoints |

The interface-0 class/subclass and class-specific descriptor resemble a DFU-related interface. This audit does not establish its protocol or authorise any DFU request.

Interface 6 is vendor-specific, not declared as a standard MIDI Streaming interface. Linux's Mbox 2 quirk maps endpoint `0x02` OUT and `0x81` IN to its MIDI path. The additional bulk IN endpoint `0x82` is not accounted for by that mapping. Do not assume it is a proprietary audio-control channel.

## 3. AudioControl descriptor graph

Interface 1's AudioControl header is:

```text
0C 24 01 00 01 60 00 04 02 03 04 05
```

Decoded:
- Audio Device Class 1.0 (`bcdADC = 0x0100`)
- `wTotalLength = 0x0060` (96 bytes)
- Four streaming interfaces: 2, 3, 4 and 5

The AudioControl descriptors contain four Input Terminal / Output Terminal pairs:

| Entity | Descriptor type | Terminal type | Channels | Connection |
|---:|---|---|---:|---|
| 5 | Input Terminal | USB Streaming `0x0101` | 2 | feeds output terminal 6 |
| 6 | Output Terminal | Analog connector `0x0601` | — | source 5 |
| 7 | Input Terminal | USB Streaming `0x0101` | 2 | feeds output terminal 8 |
| 8 | Output Terminal | Analog connector `0x0601` | — | source 7 |
| 1 | Input Terminal | Analog connector `0x0601` | 2 | feeds output terminal 2 |
| 2 | Output Terminal | USB Streaming `0x0101` | — | source 1 |
| 3 | Input Terminal | Analog connector `0x0601` | 2 | feeds output terminal 4 |
| 4 | Output Terminal | USB Streaming `0x0101` | — | source 3 |

All channel configurations are `0x0003` (left and right). The AS terminal links are:
- Interface 2 → terminal 5
- Interface 3 → terminal 7
- Interface 4 → terminal 2
- Interface 5 → terminal 4

These links are internally consistent with two playback paths and two capture paths.

**Descriptor labelling discrepancy:** terminal IDs 1 and 3 both use generic Analog Connector `0x0601`. The second physical capture pair is known from the original driver/device design to carry S/PDIF, but its terminal is not labelled as the USB-IF S/PDIF terminal type `0x0605`. This may affect how a generic host describes the connector, but it does not by itself explain why no CoreAudio streams are published.

There are no Feature Unit, Mixer Unit, Selector Unit, Clock Source or Clock Selector descriptors in this ADC1 graph. Therefore standard USB Audio controls do not describe the Mbox's hardware controls, and the clock topology is not explicitly represented as it would be in ADC2.

## 4. AudioStreaming formats and endpoint attributes

All three default active data streams use Type-I PCM:
- two channels;
- three-byte subframes;
- 24-bit resolution;
- continuous sample-frequency range 8,000–48,000 Hz.

### Interface 2 — playback

Alternates 2 and 3 have the same format and endpoint topology:
- AS General terminal link 5;
- endpoint `0x03` OUT, isochronous asynchronous data, max packet 296, interval 1;
- endpoint `0x83` IN, isochronous no-synchronisation endpoint, 3-byte packet, interval 1, `bRefresh=2`;
- endpoint `0x03` has `bSynchAddress=0x83`.

This is the UAC1 explicit-feedback relationship. UAC1's endpoint descriptor uses the no-synchronisation type and the OUT endpoint's `bSynchAddress` to identify the feedback pipe; do not misclassify `bmAttributes=0x01` as an ordinary audio data endpoint.

### Interface 3 — alternate playback path

Alternates 2 and 3 use terminal link 7 and the corresponding data/feedback endpoints `0x04` OUT and `0x84` IN. Alternate 6 is a separate Type-II AC3 format path. The original driver's AC3/alt-6 configuration table is inconsistent, so this path remains excluded from the replacement's initial profile.

### Interfaces 4 and 5 — capture

Both interfaces expose two-channel, packed 24-bit Type-I PCM, with max packet 296 and interval 1.

| Interface / alternate | Endpoint | `bmAttributes` | Synchronisation | Class-specific endpoint attributes |
|---|---|---:|---|---:|
| 4 / 2 | `0x85` IN | `0x05` | Asynchronous | `0x00` |
| 4 / 3 | `0x85` IN | `0x0D` | Synchronous | `0x01` (sampling-frequency control) |
| 5 / 2 | `0x86` IN | `0x05` | Asynchronous | `0x00` |
| 5 / 3 | `0x86` IN | `0x0D` | Synchronous | `0x01` (sampling-frequency control) |

This is a material difference between alternate 2 and alternate 3: the two capture endpoints change from asynchronous to synchronous, and alternate 3 advertises endpoint sampling-frequency control.

At 48 kHz, a stereo 24-bit data stream carries 288 bytes per 1 ms USB frame (48 × 2 × 3); the 296-byte maximum accommodates the descriptor's packet capacity. Full-speed UAC1 uses 1 ms service intervals.

## 5. Original Digidesign selection versus Apple's published selection algorithm

The exact original Mavericks driver reverse-engineering already establishes:

| Original preference | Enabled stream interfaces | Selected alternate |
|---|---|---:|
| Internal clock, AC3 off (default) | 2, 4, 5 | 3 |
| S/PDIF clock, AC3 off | 2, 4, 5 | 2 |
| AC3 preference | interface 3 path | 6 (unresolved/inconsistent) |

The original default therefore selects synchronous capture endpoints 4/5 alt 3. The S/PDIF preference selects asynchronous capture endpoints 4/5 alt 2.

The public AppleUSBAudio source snapshot `273.4.1` (the published legacy source, not a claim about the exact current macOS binary) contains this default-format algorithm in `AppleUSBAudioStream::GetDefaultSettings`:

1. Try stereo 16-bit at the supplied default sample rate.
2. If unavailable, try mono 16-bit.
3. If those fail, iterate alternate settings from the first nonzero alternate and select the first supported PCM alternate at that rate.
4. For this descriptor, the first PCM alternate is alternate 2.

The Mbox exposes 24-bit PCM, not 16-bit PCM, so this legacy Apple implementation would fall through to alternate 2 for interfaces 2, 3, 4 and 5. It would not reproduce the original Digidesign driver's default Internal-clock selection of alternate 3.

This is a strong, concrete candidate for a clock-mode mismatch. It also aligns with TN3190's warning that ADC1 does not robustly describe clock relationships and that Apple infers clocking from sample-rate lists and endpoint synchronization types.

**Limits:** the Apple source snapshot is old and the current macOS implementation may differ. The code proves the behaviour of that source revision only. It does not prove the exact alternate settings chosen by the current Apple driver, nor that alternate 2 necessarily prevents stream publication. The current device's zero-stream state still needs a separate explanation.

## 6. What Apple's current documentation tells us

Apple TN3190 states:
- ADC1 has no robust way to describe how clocks are shared between streams.
- The Apple USB Audio driver infers the clocking model from sample-rate lists and endpoint synchronization types, but this is not always possible.
- Type-I PCM is supported.
- The Apple driver supports UAC1 devices and the Mbox's 24-bit PCM format family is not inherently unsupported.
- If a custom AudioServerPlugIn replaces Apple's USB Audio driver, a codeless dext must set `InhibitAudioClassDriver`.
- Beginning with macOS Tahoe 26, Apple no longer publishes the old `AppleUSBAudioEngine`, `AppleUSBAudioDevice` and `AppleUSBAudioStream` IORegistry services. Current software must use CoreAudio APIs for audio-device state rather than depending on those legacy registry objects.

The last point matters to the control-app architecture: keep CoreAudio device discovery through public CoreAudio APIs and USB ownership observation through current IOUSBHost services. Do not make a production feature depend on legacy IOAudioFamily registry properties.

## 7. Implications for the alternative driver

1. Do not copy MboxDIY's hard-coded alternate 2 as the default. The original driver's default Internal profile is alternate 3.
2. Do not assume the Apple class driver will select alternate 3. Its legacy published algorithm suggests it may select the first PCM alternate (2) instead.
3. Do not try to force alternate 3 through a second process while Apple's driver owns the interface. That would be an ownership conflict, not a safe configuration API.
4. Keep the 4-in/2-out channel map based on interfaces 2, 4 and 5; interface 3 is not part of the default profile.
5. Keep the two capture streams synchronised by a common sample timeline if a direct engine ever becomes supportable.
6. Preserve 24-bit PCM. Apple's support for Type-I PCM means 24-bit is not inherently excluded, but the exact CoreAudio physical format must be measured.
7. Treat the no-dext Apple-native route as blocked until actual CoreAudio stream objects and channel counts are observed. A HAL shim cannot repair a missing underlying physical stream.

## 8. Next static tasks

- Inspect the Apple parser's UAC1 connection-graph and stream-interface handling against the exact Mbox descriptor graph, especially the four terminal links and the absence of Feature Units.
- Inspect the current source snapshot's stream-format/endpoint selection path for the exact `0x83` feedback association and the 24-bit byte-order assumptions.
- Compare the original driver's default alternate 3 and endpoint sample-rate requests with the Apple parser's alternate-2 fallback.
- Keep the current macOS runtime implementation distinct from the 2010 Apple source snapshot.
- Do not send a new vendor request, set an alternate, reset/re-enumerate, or terminate `usbaudiod` as part of this research.

## References

- Saved descriptor: https://github.com/Jezzagitnz/mbox2-resurrection/blob/driverkit-foundation/research/usb/mbox2_configuration_descriptor.bin
- Original default alternate-setting analysis: https://github.com/Jezzagitnz/mbox2-resurrection/blob/mbox2-matt-integration/research/standard-mbox2-default-altsetting-and-interface-selection-2026-12-15.md
- Original sample-rate request targets: https://github.com/Jezzagitnz/mbox2-resurrection/blob/mbox2-matt-integration/research/standard-mbox2-default-sample-rate-request-targets-2026-12-15.md
- Apple TN3190: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations
- Apple legacy source snapshot: https://github.com/nickdowell/AppleUSBAudio-273.4.1
- USB Audio Class 1.0 specification: https://www.usb.org/sites/default/files/audio10.pdf
- USB terminal type definition: https://www.usb.org/sites/default/files/termt10.pdf

No hardware or Mbox USB endpoint was accessed for this audit.


## 9. Direct comparison with the published AppleUSBAudio 273.4.1 parser

The legacy Apple source was inspected beyond its default-format selector:

- `AUAControlDictionary::parseACInterfaceDescriptor` accepts ADC 1.0, reads the AC header's `bInCollection` and interface-number array, and parses Input Terminal and Output Terminal descriptors.
- `AUAConfigurationDictionary::parseConfigurationDescriptor` obtains the streaming-interface list from that AudioControl header and dispatches each listed AudioStreaming interface to `AUAStreamDictionary::parseASInterfaceDescriptor`.
- `AUAStreamDictionary::parseASInterfaceDescriptor` supports Format Type I and Type III, reads channel count, subframe size, bit resolution and continuous sample-rate minimum/maximum, then records standard endpoint descriptors including `bRefresh` and `bSynchAddress`, followed by the class-specific endpoint descriptor.
- The Mbox descriptor's four interface numbers, terminal links, Type-I PCM descriptors, continuous sample-rate ranges, endpoint descriptors and class-specific endpoint descriptors fit the structures this legacy parser expects.

This reduces the likelihood that the descriptor is simply malformed for that historical Apple parser. It does not establish that the current macOS user-space USB Audio driver uses the same parser or has no additional constraints.

### Default format selection is still significant

The same source's `AppleUSBAudioStream::GetDefaultSettings` tries stereo 16-bit, then mono 16-bit, before falling back to the first supported PCM alternate. The Mbox's first PCM alternate is alternate 2. The original driver, by contrast, selects alternate 3 for its default Internal-clock preference.

Therefore the alternate-setting mismatch remains a concrete compatibility concern even though the descriptors are structurally parseable by the legacy source.

### The firmware-ready gate is a separate, possibly earlier blocker

The original Digidesign startup path calls its one-byte `FirmwareHandshake(false)` before `RayDevice::CreateAudioEngines()`. Linux independently documents a device-level `C0/85` 18-byte status request as its Mbox 2 onboard-firmware boot sequence and refuses to continue unless byte 0 is `0x02` READY. MboxDIY uses that Linux-style request but continues even when READY is absent.

The companion `DigidesignMbox2Boot.kext` and Mbox2CS analysis establishes a different operation: `MessageId = 3` is delivered to the boot service and dispatches to `IOUSBDevice::ReEnumerateDevice(0)`. No firmware image transfer was found in that boot-kext path. Do not conflate that re-enumeration request with either `C0/85` handshake.

The current control-app branch already contains manual-only methods `performFirmwareHandshakeProbe()` and `performFirmwareHandshakePolling()`, using an ordinary device-level open and the original one-byte request. They are not called automatically. The previous modern one-byte attempt ended in `kIOReturnNoDevice` with a changed USB session identity. This could be a session/re-enumeration side effect or an error; it has not been resolved. No further request is proposed here.

### Current ranking of explanations for zero streams

1. **Device not past its required Mbox-specific readiness/boot state.** The original driver performs a Mbox-specific handshake before audio-engine creation; Apple's generic class driver does not know this protocol. This is the strongest architectural gap, but the exact response semantics and current runtime state remain unproven.
2. **Alternate-setting / clock-mode mismatch.** The original default is alternate 3 (Internal), while the historical Apple default-format fallback chooses the first PCM alternate, alternate 2. ADC1 clock inference is ambiguous. This is a concrete secondary candidate.
3. **Current Apple driver parser/runtime incompatibility not represented in the legacy source snapshot.** The 2010 source structurally accepts the descriptors, but current macOS Tahoe's user-space driver is not available for equivalent source inspection.
4. **Physical capture terminal mislabelling.** The S/PDIF input is described as generic Analog Connector `0x0601`; this may affect connector identification but is not a sufficient explanation for zero streams.

None of these explanations is confirmed. They must remain separate hypotheses until current runtime evidence distinguishes them.
