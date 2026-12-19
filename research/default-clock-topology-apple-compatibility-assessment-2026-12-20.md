# Default Mbox 2 clock topology: Apple USB Audio compatibility assessment

Date: 2026-12-20

## Scope

This note reassesses whether the Mbox 2's default internal-clock PCM descriptors are likely to be rejected by Apple's USB Audio class driver because of UAC1 clock ambiguity. It combines the saved configuration descriptor, the original Digidesign driver analysis and Apple's TN3190. Static analysis only; no hardware operations.

## 1. Default internal-clock mode is comparatively straightforward

The original driver selects alternate setting 3 for normal PCM when the clock-source preference byte is not 1. The descriptor shows:

- Interface 2 playback: asynchronous OUT endpoint 0x03 with explicit three-byte feedback endpoint 0x83.
- Interface 4 analogue capture: synchronous IN endpoint 0x85.
- Interface 5 S/PDIF capture: synchronous IN endpoint 0x86.

Both capture streams advertise the same Type I PCM format:
- two channels;
- three-byte subframes / 24-bit resolution;
- 44.1 and 48 kHz are the original driver's explicit valid rates;
- the same full-speed interval and packet geometry.

The original capture engine also consumes both interface rings on one common sample-frame timeline. It takes the minimum ready-frame count across the two services and transfers the same sample-frame range from each pair. The original design therefore assumes that the two capture pairs share one sample clock in this mode.

This is materially simpler than a device with two independent free-running capture clocks. It gives Apple two synchronous capture streams with matching rates and a common-clock relationship supported by the original implementation.

## 2. The packet geometry matches SOF-synchronous capture

At 48 kHz, each 1 ms USB frame contains 48 sample frames. For two channels of packed 24-bit PCM, each endpoint sends:
- 48 × 2 × 3 = 288 bytes per millisecond.

The original driver requests 288 bytes per frame, while the descriptor's 296 bytes is endpoint capacity. At 44.1 kHz, the original code uses 44/45-frame packet geometry (264/270 bytes), consistent with the full-speed USB Audio virtual-frame allowance.

Apple TN3190 says synchronous input must be disciplined to USB Start-of-Frame timing and deliver the expected samples per interval. The Mbox's default alt-3 descriptor and original packet scheduler are consistent with that design, although the firmware's actual SOF clock discipline has not been independently verified.

## 3. External-clock mode is deliberately different

When the clock-source preference byte equals 1, the original driver selects alternate setting 2. The descriptor changes only the capture endpoints from synchronous (attributes 0x0D) to asynchronous (attributes 0x05); playback remains asynchronous OUT with explicit feedback.

That is consistent with a capture clock that follows a device/external source rather than USB SOF. Apple TN3190 describes asynchronous input as device-clocked, with the host adapting to the received sample rate. The physical meaning of preference value 1 remains unconfirmed, so do not yet call it S/PDIF mode.

## 4. Revised assessment of the Apple clock-inference hypothesis

Apple's documented ADC1 clock-inference limitation remains relevant in general, especially for the external-clock path. However, it is not currently the strongest explanation for missing streams in the default internal-clock mode:

- interfaces 4 and 5 use the same sync type in the default mode;
- they advertise identical sample-rate ranges and channel/format structure;
- the original driver treats them as one shared sample-frame timeline;
- playback uses the standard asynchronous OUT + explicit feedback pattern.

The default clock topology therefore appears intentionally coherent and plausibly inferable by Apple's class driver. We should not continue treating “UAC1 cannot describe multiple clocks” as the leading cause without contrary evidence.

This does not prove that the current Tahoe `usbaudiod` implementation accepts the device. It also does not prove that the firmware is already ready when Apple begins initialisation.

## 5. Main investigation priority after this reassessment

1. Determine whether the Mbox-specific vendor readiness handshake must happen before Apple configures the streaming interfaces.
2. Correlate the passive USB/CoreAudio lifecycle to distinguish USB device/session loss from a class-driver stream-construction failure.
3. Resolve the original driver's exact `SetPrimaryInterfaceForExternalSampleRateChanges` target and clock-source preference setter, primarily to understand the external-clock mode.
4. Keep the S/PDIF terminal-type mismatch as a secondary descriptor cleanup issue, not a presumed stream-publication blocker.

The original driver sequence performs configuration and its one-byte vendor handshake before creating audio engines. Apple's class driver does not know this device-specific protocol. This is a stronger concrete mismatch between the two startup models than the default internal-clock descriptors presently reveal.

## 6. Sources and evidence

- Apple TN3190: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations
- Original driver capture reconstruction: `research/adaptive-read-capture-and-pair-alignment-2026-12-18.md`
- Original driver clock selection: `research/sample-rate-clock-control.md`
- Descriptor and terminal-type audit: `research/uac1-descriptor-clock-topology-audit-2026-12-20.md`

No USB request, interface open, alternate-setting change, reset, firmware modification or hardware operation was performed.
