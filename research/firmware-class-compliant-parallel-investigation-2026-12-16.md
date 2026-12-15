# Firmware route — parallel feasibility investigation

**Status:** research only; no firmware write or hardware experiment authorised.  
**Target:** standard Digidesign Mbox 2 (VID 0x0dba, PID 0x3000), not Mbox 2 Mini.

## Decision

Investigate firmware as a parallel route to the user-space USB/Core Audio implementation. Keep the existing driver route active. Do not assume that Mbox 2 Mini firmware, board design, EEPROM layout, or recovery procedure applies to the standard Mbox 2.

Two candidate outcomes:
1. A conservative firmware revision that preserves the original device protocol but fixes compatibility or boot behaviour.
2. A USB Audio Class 1.0 firmware design that exposes the standard Mbox 2's full useful audio capability to the operating system's built-in class driver.

The second outcome is attractive but substantially more ambitious. It requires proving the actual controller, codec topology, endpoint/DMA resources, clocking, digital S/PDIF routing, analog controls, and hardware-specific GPIO/reset/mute behaviour.

## Confirmed standard Mbox 2 facts

- Our unit identifies as Digidesign Mbox 2, VID 0x0dba / PID 0x3000, firmware/device revision 1.38.
- The original driver supports 44.1 and 48 kHz; the standard default path uses Internal clock and exposes 2 output / 4 input channels, with inputs 3/4 representing S/PDIF.
- The official v1.43 updater release note dated 16 December 2006 says it fixes a S/PDIF-to-DAT sample-rate lock issue at 48 kHz and says v1.43 remains compatible with supported Pro Tools LE versions. It does not publish a general modern-OS compatibility change.
- Do not update the user's working 1.38 unit. A newer official version is not evidence of class-compliant descriptors or safe rollback.

## Important related project: Mbox 2 Mini open firmware

The public project `ItsMeATaco/mbox2-mini-open-firmware` is an important feasibility reference, but it is explicitly for **Mbox 2 Mini**, not the standard Mbox 2. pid.codes identifies that Mini's controller as TI TUSB3200A and describes a replacement USB Audio Class 1.0 firmware with stereo playback and capture, plus a vendor diagnostics/update interface.

This proves that a related Mbox 2-family product can be made class-compliant on its own hardware. It does **not** prove:
- the standard Mbox 2 uses the same USB controller or board revision;
- the Mini firmware binary or pin map is compatible;
- the standard Mbox 2 can be made class-compliant with the same endpoint/codec design;
- the Mini's first-flash method or recovery process is safe for the standard unit.

Next static task: inspect the Mini project's source, hardware assumptions, EEPROM image builder, bootloader assumptions, installer, and recovery mechanism. Treat it as a design reference only; do not reuse its firmware image or flashing commands on the standard Mbox 2.

## TI TUSB3200 technical reference — conditional, not yet board identification

The TI TUSB3200 data manual documents a USB 1.1 / USB Audio Class 1.0 streaming controller with:
- 8052-compatible MCU;
- 4 KiB boot ROM and 8 KiB application RAM;
- external I2C EEPROM boot;
- configurable USB endpoints and isochronous DMA;
- codec port supporting AC'97 and I2S modes;
- I2C, GPIO and clock-generation facilities.

Its boot process reads an EEPROM header and application image into RAM before the application connects/enumerates on USB. The manual describes 24C32 and 24C64 EEPROM formats and a header containing signature, version, EEPROM type, data type, payload size and checksum.

This architecture is a strong candidate model only if the standard Mbox 2 board is confirmed to contain the same controller family. Existing observations about the standard unit's USB descriptors and legacy driver do not alone identify the silicon. Board-level identification is a prerequisite.

## Evidence ledger and confidence

| Claim | Status | Consequence |
|---|---|---|
| Official standard Mbox 2 v1.43 updater existed | Confirmed by official Avid/Digidesign release note | Obtain and statically inspect authentic updater packages |
| v1.43 fixes a S/PDIF/DAT sample-rate issue | Confirmed by official release note | Do not infer USB class compliance |
| Mini has an open UAC1 firmware project | Confirmed by pid.codes and its linked source | Use as comparative architecture study only |
| TI TUSB3200 supports EEPROM-loaded application firmware and UAC1 | Confirmed by TI data manual | Useful conditional reference if controller matches |
| Standard Mbox 2 contains TUSB3200/TUSB3200A | Not confirmed | Must inspect board markings or authoritative BOM/schematic |
| Standard Mbox 2 EEPROM is 24LC64 | Not confirmed | Do not assume capacity, pinout or contents |
| Standard Mbox 2 can be converted to class-compliant UAC1 | Plausible, unproven | Requires controller, codec, routing and resource proof |
| v1.43 provides a safe downgrade/recovery path | Not established | Treat firmware modification as high risk |

## Work plan

### F1 — Identify standard Mbox 2 hardware
- Search teardown photos, board photos, service documentation, component markings and credible repair reports for the exact standard Mbox 2.
- Distinguish standard / Mini / Micro / Academic boards and hardware revisions.
- Identify USB controller, EEPROM part and capacity, audio codec(s), clock circuitry, analog front-end, S/PDIF transceiver and any companion MCU.
- Record evidence source and confidence for every component. Do not infer controller from family name.

### F2 — Analyse official firmware updater packages
- Locate authentic Mac and Windows v1.38/v1.43 updater packages and verify provenance/hashes.
- Inspect package structure, executable metadata, embedded resources, firmware filenames, payload size, checksums and version-selection logic.
- Determine whether firmware payload is embedded, extracted from an archive, or expected as a separate file.
- Compare any recovered firmware payloads byte-for-byte and identify container/header formats.
- Static inspection only; never launch an updater against the user's device.

### F3 — Study the Mini open-firmware project
- Map its firmware architecture, USB descriptors, endpoint definitions, sample formats, codec setup, clocking, EEPROM image format and first-flash/recovery requirements.
- Build a comparison matrix against the standard Mbox 2's known 4-in/2-out and S/PDIF design.
- Identify reusable concepts versus Mini-only assumptions. Do not copy binaries or flashing procedures into the standard-device workflow.

### F4 — Establish a recovery strategy before any future write
- Determine whether the controller has immutable ROM bootloader, external EEPROM recovery, in-circuit programming access, or another documented recovery path.
- Identify whether EEPROM can be read and backed up non-destructively and how integrity can be verified.
- Determine whether a failed firmware image can be recovered without replacing hardware.
- No write is considered until a verified original image backup and practical recovery method exist.

### F5 — Evaluate class-compliant design
- Derive descriptors and endpoint bandwidth for the standard Mbox 2's actual capabilities at full-speed USB.
- Establish whether the controller can support required simultaneous streams and S/PDIF paths.
- Map host audio streams to codec channels, sample clocks, digital inputs, analog outputs and control functions.
- Identify required UAC1 controls, clock-source selection, sample-rate controls and any vendor-specific diagnostics.
- Compare a minimal stereo proof-of-concept with a full 4-in/2-out design. Do not claim class compliance if digital inputs or required clock functions are omitted.

### F6 — Decision gate
Firmware work proceeds beyond research only if all are established:
1. exact standard Mbox 2 controller and board revision;
2. authentic firmware image and documented format;
3. complete original-image backup method;
4. credible recovery route;
5. verified hardware/resource feasibility for the intended firmware;
6. explicit user approval for a separately documented bench test.

## Safety boundaries

Until the decision gate is passed:
- no firmware updater execution against hardware;
- no USB vendor request experimentation;
- no EEPROM writes, erase, flash or programming;
- no speculative bootloader/DFU entry;
- no reset/re-enumeration experiments;
- no use of Mbox 2 Mini firmware on the standard Mbox 2;
- no test on the user's only working unit.

Prefer analysis of public source, official documentation, updater binaries and independently obtained board images. Any later physical work should use a spare/replaceable unit and a verified recovery plan.

## Primary references

- Official Digidesign/Avid Mbox 2 Firmware Updater v1.43 release note (16 Dec 2006): https://akmedia.digidesign.com/support/docs/Mbox2_Firmware_v143_33126.pdf
- Mbox 2 Mini open firmware hardware/project record: https://pid.codes/1209/4D32/
- Mbox 2 Mini open firmware source: https://github.com/ItsMeATaco/mbox2-mini-open-firmware
- TI TUSB3200 data manual (SLAS240): https://www.keil.com/dd/docs/datashts/ti/tusb3200.pdf
- Linux Mbox 2 boot quirk source, useful for independent protocol comparison: https://kernel.googlesource.com/pub/scm/linux/kernel/git/jesper/cris/%2B/refs/heads/linux-next/sound/usb/quirks.c

## Initial conclusion

A firmware-based class-compliant route is technically credible enough to investigate because a closely related Mbox 2 Mini has an open UAC1 implementation and TI's TUSB3200 family is designed for EEPROM-loaded USB audio firmware. The decisive unknown is whether the **standard** Mbox 2 uses compatible silicon and whether its 4-in/2-out plus S/PDIF topology fits that controller's resources. Establish the exact board before making any firmware design or recovery assumptions.


## Addendum — new standard Mbox 2 component evidence (16 December 2026)

A Japanese repair/firmware report specifically about the **standard Digidesign Mbox 2** (VID/PID 0dba:3000) identifies the following components:

| Function | Reported part |
|---|---|
| USB streaming controller | Texas Instruments TUSB3200C |
| A/D converter | Cirrus Logic CS5361 |
| D/A converter | Cirrus Logic CS4392 |
| S/PDIF transceiver | Cirrus Logic CS8427 |
| EEPROM | 24LC64 (reported in the author's recovery account) |

Source: https://wave.hatenablog.com/entry/2021/09/04/080800

The report also records a successful update of a standard Mbox 2 from firmware 1.24 to 1.43 using Windows XP, after resolving an updater driver-file placement issue. It says the updater's 7,945-byte firmware payload is identical in the Intel Mac, PowerPC Mac and Windows updater packages, with SHA-256:
`125ded78541ca97c483b3bfc0a0d8c2e5ddfdc3a811bda7e817b82a3b8b394f0`.

The author's account of an EEPROM recovery involved desoldering the 24LC64. This is evidence that recovery may require board-level rework on at least one unit, not a safe or recommended recovery plan. We will not repeat that procedure on the user's hardware.

### Impact on feasibility

This is a major improvement in the evidence base: the standard Mbox 2 appears to use the same broad TUSB3200 controller family that makes EEPROM-loaded firmware and UAC1 technically plausible. However, the Mini's TUSB3200A and the standard unit's reported TUSB3200C must still be treated as distinct variants until their datasheets, pin compatibility, firmware toolchains and board wiring are compared.

The component combination also clarifies the full signal path that a class-compliant replacement would need to preserve:
- CS5361 stereo ADC for analog inputs;
- CS4392 stereo DAC for analog outputs;
- CS8427 S/PDIF transceiver;
- TUSB3200C USB controller and its codec/serial interface.

The standard device's 4-input/2-output logical capability is not equivalent to four analog inputs: the additional stereo input pair is digital S/PDIF. A replacement firmware would need to configure and route the CS8427 appropriately, not merely copy the Mini's stereo UAC descriptor layout.

### Bandwidth constraint

At 24-bit / 48 kHz, the standard device's documented logical 4-in / 2-out capability corresponds to 6 channels, or 6.912 Mbit/s of raw audio payload before USB packet/protocol overhead. The community report calculates 9.216 Mbit/s by counting 2 analog + 2 S/PDIF capture and 2 analog + 2 S/PDIF playback channels; that appears to assume an independent S/PDIF output stream. Our existing routing evidence says S/PDIF output mirrors the analog outputs, so the 9.216 Mbit/s figure should not be adopted as the device's normal simultaneous channel count without further confirmation. Full-speed USB's 12 Mbit/s signalling rate is not all available to isochronous payload, so endpoint scheduling, packetisation, feedback/synchronisation and actual supported simultaneous modes still need a proper bandwidth budget.

### Immediate next checks

1. Verify TUSB3200C against TI's TUSB3200/TUSB3200A documentation and identify any silicon-revision differences.
2. Obtain independent photos or markings from the user's exact board revision before treating the parts list as confirmed for that unit.
3. Statistically inspect the official v1.43 `firmware.bin` (hash above) and compare its structure with the TUSB3200 EEPROM header documented by TI. Do not write it to hardware.
4. Inspect the Mini firmware source and produce a differences matrix for controller variant, codec, I/O channels, S/PDIF, clocks, endpoints and boot/recovery.
5. Find a non-destructive way to read/backup the standard Mbox 2 EEPROM and validate restoration on a spare board before any write is considered.

### Updated conclusion

The firmware route is now more than a generic possibility: there is credible, model-specific community evidence that the standard Mbox 2 uses a TUSB3200C and 24LC64-class EEPROM, and that its official updater carries a reproducible 7,945-byte firmware image. The open Mini firmware is a useful adjacent implementation, but not a drop-in solution. The next gating question is whether the standard Mbox 2's TUSB3200C + CS5361/CS4392/CS8427 topology can be driven by a custom UAC1 application while preserving the S/PDIF and clocking functions—and whether we can establish a safe recovery path.


## Addendum — correct the simultaneous-bandwidth assumption

A review against the established standard Mbox 2 routing facts found that the 9.216 Mbit/s figure quoted in the community article counts four playback channels (analog stereo plus a separate S/PDIF stereo output). Our existing project evidence says S/PDIF output mirrors the analog outputs, while the device is logically 4-in / 2-out (the four inputs comprise analog stereo plus S/PDIF stereo). The working estimate for six simultaneous 24-bit / 48 kHz channels is therefore 6.912 Mbit/s raw payload. This is still before USB protocol overhead and is not a proof of feasibility. The discrepancy is explicitly left open pending a board-level / firmware-routing cross-check.
