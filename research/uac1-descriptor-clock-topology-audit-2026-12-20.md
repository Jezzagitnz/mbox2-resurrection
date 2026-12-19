# Mbox 2 UAC1 descriptor and clock-topology audit

Date: 2026-12-20

## Purpose

Re-examine the preserved 646-byte configuration descriptor against the official USB Audio Class 1.0 specification and Apple's TN3190. This is a static analysis of the repository's saved descriptor, not a new hardware capture.

Descriptor source:
- `research/usb/mbox2_configuration_descriptor.bin`
- Git blob: `8fb8634f839d4f8cf4fd82e1ca9acd994ef53baa`
- Configuration header declares `wTotalLength=646`.

## 1. Playback feedback linkage is present

The initial manual decode incorrectly suggested that the playback endpoint did not point to its feedback endpoint. Re-fetching and decoding the exact 646-byte file corrected that error.

Interface 2, alternate settings 2 and 3:
- OUT endpoint `0x03`: `09 05 03 05 28 01 01 00 83`
  - isochronous asynchronous;
  - maximum packet size 296;
  - interval 1;
  - `bSynchAddress=0x83`.
- IN endpoint `0x83`: `09 05 83 01 03 00 01 02 00`
  - isochronous, no synchronisation;
  - three-byte feedback payload;
  - interval 1;
  - `bRefresh=2`, `bSynchAddress=0`.

Interface 3 has the equivalent pair `0x04` OUT and `0x84` IN.

This is the expected UAC1 explicit synchronisation arrangement for an asynchronous audio sink: the OUT data endpoint identifies the associated IN synchronisation endpoint through `bSynchAddress`; the feedback packet is three bytes at full speed. See USB Audio Class 1.0 §3.7.2.2 and §4.6.2.1:
https://www.usb.org/sites/default/files/audio10.pdf

**Conclusion:** do not treat playback feedback linkage as a descriptor defect. The preserved descriptor contains the expected association.

## 2. Capture interfaces offer two different synchronisation modes

Interface 4:
- alternate setting 2: endpoint `0x85`, `bmAttributes=0x05` (asynchronous);
- alternate setting 3: endpoint `0x85`, `bmAttributes=0x0D` (synchronous).

Interface 5:
- alternate setting 2: endpoint `0x86`, `bmAttributes=0x05` (asynchronous);
- alternate setting 3: endpoint `0x86`, `bmAttributes=0x0D` (synchronous).

Both interfaces advertise the same Type I format: two channels, three-byte subframes, 24-bit resolution, continuous 8–48 kHz range. The original driver analysis says its normal non-AC-3 path chooses alternate setting 3 unless the clock-source preference byte equals 1, in which case it chooses alternate setting 2.

This is important: the two capture interfaces are not simply fixed, identical synchronous streams. Each has both asynchronous and synchronous alternate settings, and the original driver selects between them according to its clock-source preference.


## 4. Terminal types may be semantically inaccurate for S/PDIF paths

The AudioControl topology contains four external terminal entities. In the preserved descriptor, all four use terminal type `0x0601` (generic analog connector):
- Input Terminal 1 feeds Output Terminal 2, which is linked to capture interface 5.
- Input Terminal 3 feeds Output Terminal 4, which is linked to capture interface 4.
- Output Terminal 6 is fed by playback interface 2.
- Output Terminal 8 is fed by playback interface 3.

USB Terminal Types Release 1.0 defines `0x0601` as a generic analog connector and `0x0605` as an S/PDIF interface:
https://www.usb.org/sites/default/files/termt10.pdf

The Linux Mbox 2 quirk implements interface 4 as the two-channel capture stream; the original Digidesign driver creates both capture engines on interfaces 4 and 5. Given the product's documented two analog plus two S/PDIF inputs, interface 5 is the likely S/PDIF capture path. If that mapping is correct, Input Terminal 1 is labelled as analog when it should identify an S/PDIF interface. Similarly, interface 3's alternate setting 6 is the Type III IEC1937 AC-3 playback path; if it feeds the S/PDIF output, Output Terminal 8 may also be mislabelled as analog.

This is a **semantic descriptor concern**, not a malformed descriptor and not a proven cause of missing CoreAudio streams. It may, however, obscure the distinction between the internal-clock analog capture path and externally-clocked S/PDIF capture path when the host builds its device/clock model. Verify the interface-to-physical-I/O mapping in the original driver before treating this as a confirmed defect.

Apple TN3190 explicitly lists Type III IEC1937 AC3 among the USB audio formats supported by Apple's USB Audio driver. Therefore, the mere presence of interface 3's AC-3 alternate setting is not by itself evidence of an unsupported format:
https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations

## 5. Why Apple's ADC1 clock inference remains a strong lead

Apple TN3190 explains that ADC1 does not robustly describe whether multiple streams share one clock. Clock information is embedded in each stream's format and endpoint synchronisation type; Apple's driver attempts to infer the intended architecture from supported sample rates and endpoint sync types, but cannot always do so.

Source:
https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations

The Mbox 2 exposes separate two-channel capture streams on interfaces 4 and 5, with matching sample-rate ranges and selectable asynchronous/synchronous modes. The original driver also contains a primary-interface selection path for external sample-rate changes. These facts make the relationship between the two capture streams and the device's clock domain a high-value reverse-engineering target.

This is a hypothesis about a possible Apple class-driver stream-publication failure, not a proven root cause. The vendor-specific readiness handshake remains a separate possible prerequisite.

## 4. Next static-analysis targets

1. Resolve how the original driver selects the primary interface for external sample-rate changes and whether interface 4 or 5 is authoritative.
2. Map the physical source and channel ordering represented by capture interfaces 4 and 5.
3. Determine whether the two capture streams share one ADC/sample clock, use independent converters, or are synchronised by firmware.
4. Trace how the clock-source preference selects alternate setting 2 versus 3 and how that affects both capture interfaces.
5. Correlate the clock model with the original driver's engine creation and stream-start sequence.
6. Keep the vendor handshake investigation separate: determine whether it gates device readiness before the class driver can use otherwise valid descriptors.

## 5. Custom firmware relevance (secondary only)

If the native macOS route ultimately fails, this descriptor audit gives a concrete target for a firmware-level compatibility correction: preserve the working playback feedback linkage and make the capture clock relationship unambiguous and truthful. It does not justify a firmware rewrite now. Processor identification, descriptor ownership, firmware image structure and a recoverable update path remain prerequisites.

No firmware image was modified, no hardware was contacted, and no firmware write or device state change was attempted.
