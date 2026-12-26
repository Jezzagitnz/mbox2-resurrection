# Mbox 2 capture synchronisation mode and clock-preference analysis

Date: 2026-12-20

## Scope

This note correlates the saved USB descriptors with the original Mavericks driver's alternate-setting selection and Apple's current USB Audio guidance. It is static analysis only; no USB request, interface open, alternate-setting change, reset or stream operation was performed.

Sources:
- Saved 646-byte descriptor: `research/usb/mbox2_configuration_descriptor.bin`
- Original-driver analysis: `research/stream-alternate-settings.md` and `research/sample-rate-clock-control.md`
- Apple TN3190: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations
- USB Audio Class 1.0 specification: https://www.usb.org/sites/default/files/audio10.pdf

## 1. The preference byte changes capture synchronisation, not playback transport

The original driver's `RayEngine::GetAlternateSetting` selects alternate setting 2 when the clock-source preference byte equals 1, and alternate setting 3 otherwise (unless the separate AC-3 branch selects interface 3 alternate setting 6).

Re-decoding the saved descriptor confirms:

| Streaming interface | Alt 2 endpoint | Alt 3 endpoint | Difference |
|---|---|---|---|
| 2 playback | OUT 0x03, attributes 0x05; feedback IN 0x83 | Same | No endpoint synchronisation difference |
| 4 capture | IN 0x85, attributes 0x05 | IN 0x85, attributes 0x0D | Asynchronous vs synchronous |
| 5 capture | IN 0x86, attributes 0x05 | IN 0x86, attributes 0x0D | Asynchronous vs synchronous |

Interface 3's PCM alternate settings 2 and 3 also retain the same asynchronous OUT + explicit feedback arrangement; its separate alternate setting 6 is the Type III IEC1937 AC-3 path.

The endpoint attributes decode as:
- `0x05`: isochronous, asynchronous synchronisation type;
- `0x0D`: isochronous, synchronous synchronisation type.

Thus, for normal PCM operation, the preference byte changes the synchronisation declaration for **both capture streams**, while leaving the playback endpoint synchronisation arrangement unchanged. This is a more precise interpretation than saying that it simply chooses a generic alternate setting.

## 2. Why this matters to Apple's USB Audio driver

Apple TN3190 distinguishes the two input modes:

- Synchronous input must be disciplined to USB Start-of-Frame timing (or use an ASRC) and should deliver the expected frame count for each interval.
- Asynchronous input follows the device's own clock; the host adapts to the delivered sample rate within the ADC tolerance.

This makes the Mbox's two capture modes meaningful:
- Alt 3 tells the host that capture follows USB SOF timing.
- Alt 2 tells the host that capture follows an independent device clock.

The normal driver path observed on Mavericks selected alt 3 for interfaces 2, 4 and 5. The clock-source preference value 1 selects alt 2 instead. The code name suggests this byte represents a clock-source selection, but its actual enum values and physical meaning remain unresolved.

**Important hypothesis:** value 1 may represent a mode in which capture is driven by an external clock (for example, incoming S/PDIF), requiring asynchronous IN endpoints. This is plausible because the preference toggles the capture endpoint synchronisation type and the driver separately tracks external sample-rate changes. It is not yet confirmed; do not label value 1 as S/PDIF or external clock until its setter/caller and the primary-interface selection path are decoded.

## 3. Consequence for the zero-stream problem

The descriptors do not show an obviously invalid endpoint synchronisation declaration: they provide both synchronous and asynchronous capture alternatives, and the original driver deliberately selects between them.

This reduces the value of treating the capture sync type itself as a descriptor bug. The remaining questions are more specific:

1. Does the firmware actually discipline the ADC clock to USB SOF when interface 4/5 alternate setting 3 is selected?
2. Does alternate setting 2 correctly expose a free-running/external clocked capture rate when selected?
3. Does the original driver select a primary capture interface for external-rate tracking, and which physical source/interface is that?
4. Does the Apple class driver receive the same device-ready state that the original vendor handshake establishes before it tries to configure the streams?
5. Does Apple infer the two capture interfaces as a shared clock group even when the device's external-clock state makes that assumption invalid?

The last point remains a UAC1 limitation described by Apple, but the alternate-setting design appears intentional and should not be called defective without runtime evidence.

## 4. Updated priority

The next static reverse-engineering target is the original driver's clock-source preference setter and the implementation of:
- `RayEngine::SetPrimaryInterfaceForExternalSampleRateChanges` at `0xbf54`;
- `RayEngine::ActivateExternalSampleRateController` at `0xbbd0`;
- the call sites that select the primary interface and set the clock-source preference.

Resolve the interface number and the controller enum before mapping interface 4/5 to analog or S/PDIF clock roles. Keep this separate from the startup vendor-handshake investigation.

No firmware rewrite is justified by this finding. If custom firmware is ever needed, the two truthful capture modes (SOF-synchronous internal-clock capture and asynchronous externally-clocked capture) should be preserved rather than flattening both into one inaccurate mode.
