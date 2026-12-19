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
- Input Terminal 1 feeds Output Terminal 2, which is linked to capture interface 4 (analogue inputs 1–2).
- Input Terminal 3 feeds Output Terminal 4, which is linked to capture interface 5 (S/PDIF inputs 3–4).
- Output Terminal 6 is fed by playback interface 2 (analogue outputs).
- Output Terminal 8 is fed by playback interface 3 (S/PDIF output / AC-3 path).

USB Terminal Types Release 1.0 defines `0x0601` as a generic analog connector, `0x0602` as a generic digital audio interface, and `0x0605` as an S/PDIF interface:
https://www.usb.org/sites/default/files/termt10.pdf

The original engine order and Mbox 2 I/O Setup documentation establish interface 4 as analogue inputs 1–2 and interface 5 as S/PDIF inputs 3–4. The descriptor links interface 4 to Input Terminal 1 / Output Terminal 2 and interface 5 to Input Terminal 3 / Output Terminal 4. Therefore Input Terminal 3 is labelled as an analog connector when it represents S/PDIF input. Likewise, interface 2 feeds Output Terminal 6 for analogue outputs, while interface 3 feeds Output Terminal 8 and carries the Type III IEC1937 AC-3 S/PDIF playback path; Output Terminal 8 is also labelled as an analog connector rather than S/PDIF.

This is a **confirmed semantic mismatch** for the two S/PDIF paths, not a malformed descriptor and not a proven cause of missing CoreAudio streams. The USB Terminal Types specification defines 0x0601 as Analog connector, 0x0602 as Digital audio interface, and 0x0605 as S/PDIF interface. The Mbox descriptor uses 0x0601 for all four external terminals, including the two known S/PDIF paths. It may obscure the distinction between the internal-clock analogue path and externally-clocked S/PDIF path when the host builds its device/clock model, but we do not yet know whether Apple's driver uses these terminal types in clock inference or merely for endpoint presentation.

Apple TN3190 explicitly lists Type III IEC1937 AC3 among the USB audio formats supported by Apple's USB Audio driver. Therefore, the mere presence of interface 3's AC-3 alternate setting is not by itself evidence of an unsupported format:
https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations

## 5. Why Apple's ADC1 clock inference remains a strong lead

Apple TN3190 explains that ADC1 does not robustly describe whether multiple streams share one clock. Clock information is embedded in each stream's format and endpoint synchronisation type; Apple's driver attempts to infer the intended architecture from supported sample rates and endpoint sync types, but cannot always do so.

Source:
https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations

The Mbox 2 exposes separate two-channel capture streams on interfaces 4 and 5, with matching sample-rate ranges and selectable asynchronous/synchronous modes. The original driver also contains a primary-interface selection path for external sample-rate changes. These facts make the relationship between the two capture streams and the device's clock domain a high-value reverse-engineering target.

This is a hypothesis about a possible Apple class-driver stream-publication failure, not a proven root cause. The vendor-specific readiness handshake remains a separate possible prerequisite.


## 5. Historical Apple driver evidence: terminal type is unlikely to block PCM publication

I inspected the historical AppleUSBAudio 273.4.1 source after identifying the S/PDIF terminal-type mismatch:
- `AppleUSBAudioDevice::interfaceContainsSupportedFormat()` walks the streaming interface's alternate settings and checks the advertised format type. Its source comment says Type II AC-3 is unsupported; it does not reject an interface because an external terminal is labelled `0x0601` rather than `0x0605`.
- The source contains an `AppleUSBAudioStream.cpp` block that would inspect the output terminal type to identify digital output, but the relevant switch is commented out in that historical source.
- Apple TN3190 currently lists Type I PCM and Type III IEC1937 AC3 as supported formats.

This makes the wrong S/PDIF terminal labels a low-priority explanation for the missing PCM streams. The class driver's AudioControl graph still depends on terminal IDs and source links, which are present in the saved descriptor; the format filter is based on streaming-interface format descriptors. This does not prove Tahoe's `usbaudiod` has identical code, but it argues against treating the terminal type alone as a fatal graph or format error.

Sources:
- Historical AppleUSBAudio source mirror, `AppleUSBAudioDevice.cpp`: https://github.com/nickdowell/AppleUSBAudio-273.4.1/blob/master/AppleUSBAudioDevice.cpp
- Historical AppleUSBAudio source mirror, `AppleUSBAudioStream.cpp`: https://github.com/nickdowell/AppleUSBAudio-273.4.1/blob/master/AppleUSBAudioStream.cpp
- Current Apple TN3190: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations

## 6. Next static-analysis targets

1. Resolve how the original driver selects the primary interface for external sample-rate changes and whether interface 4 or 5 is authoritative.
2. Map the physical source and channel ordering represented by capture interfaces 4 and 5.
3. Determine whether the two capture streams share one ADC/sample clock, use independent converters, or are synchronised by firmware.
4. Trace how the clock-source preference selects alternate setting 2 versus 3 and how that affects both capture interfaces.
5. Correlate the clock model with the original driver's engine creation and stream-start sequence.
6. Keep the vendor handshake investigation separate: determine whether it gates device readiness before the class driver can use otherwise valid descriptors.

## 7. Custom firmware relevance (secondary only)

If the native macOS route ultimately fails, this descriptor audit gives a concrete target for a firmware-level compatibility correction: preserve the working playback feedback linkage and make the capture clock relationship unambiguous and truthful. It does not justify a firmware rewrite now. Processor identification, descriptor ownership, firmware image structure and a recoverable update path remain prerequisites.

No firmware image was modified, no hardware was contacted, and no firmware write or device state change was attempted.
