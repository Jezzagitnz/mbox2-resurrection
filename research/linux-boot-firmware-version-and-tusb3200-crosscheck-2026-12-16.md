# Linux Mbox 2 boot path and firmware-version cross-check

**Date:** 16 December 2026  
**Scope:** Static research and pure protocol modelling only. No hardware requests, resets, configuration changes, interface opens, or firmware operations.

## Executive summary

Two useful leads have emerged:

1. A board-level investigation reports the standard Mbox 2 uses a Texas Instruments TUSB3200C USB controller, with Cirrus Logic CS5361 ADC, CS4392 DAC and CS8427 S/PDIF transceiver. This remains secondary-source identification until the actual board markings are inspected.
2. The Linux USB-audio quirk uses an 18-byte boot-status request and expects response byte `0x02` for ready. A community report records firmware 1.24 staying at `0x01`, while the same device reached `0x02` after updating to 1.43. The user's firmware 1.38 is not covered by a verified test.

The Linux exchange is not the same request as the original Mavericks driver's one-byte poll. Do not merge them.

## 1. Reported Mbox 2 board components

A detailed community teardown/update article identifies the following parts in a standard Mbox 2:

| Function | Reported component |
|---|---|
| USB streaming controller | Texas Instruments TUSB3200C |
| ADC | Cirrus Logic CS5361 |
| DAC | Cirrus Logic CS4392 |
| S/PDIF transceiver | Cirrus Logic CS8427 |

Source: https://wave.hatenablog.com/entry/2021/09/04/080800

This is a useful lead, not yet a primary-source verification of the user's board revision. Do not assume every Mbox family model uses this exact arrangement.

## 2. What TI's TUSB3200 documentation establishes

TI reference designs and application notes for the TUSB3200 family describe:

- USB 1.1 full-speed operation at 12 Mbps;
- USB Audio Class 1.0 support in a reference design;
- an internal 8051/8052 microcontroller;
- an external serial EEPROM used to hold application firmware;
- automatic loading of EEPROM contents into TUSB3200 memory at startup;
- an 8 KiB EEPROM recommendation matching the TUSB3200A EVM's RAM size;
- firmware-controlled audio streaming and clock synchronisation between USB frames and the audio codec/DSP side.

The reported Mbox v1.43 payload is 7,945 bytes (0x1F09), which is close to the 8 KiB size documented for the TUSB3200A EVM. That size relationship is suggestive of a TUSB3200 application image, but it is not proof of the image's target, load address, memory layout or update destination. The TI EVM documentation concerns TUSB3200A and a reference board, not the Mbox 2's reported TUSB3200C implementation.

References:
- TUSB3200A EVM2 guide (EEPROM loading, 8 KiB memory match and 8051/8052 tools): https://www.ti.com/lit/ug/slau062a/slau062a.pdf
- https://www.ti.com/lit/ug/slau063/slau063.pdf
- https://www.ti.com/lit/ug/slau062a/slau062a.pdf
- https://www.ti.com/lit/an/slea002/slea002.pdf
- https://www.ti.com/jp/lit/ug/slau064/slau064.pdf

These are TI reference designs, not the Digidesign Mbox 2 schematic. They establish that the controller family can host programmable UAC1 audio behaviour. They do not prove that the Mbox 2's particular EEPROM, firmware, DSP links, codec routing, or update bootloader are identical to those reference designs.

The reported Mbox 2 audio chips imply the TUSB3200 firmware must coordinate more than USB descriptors: it must preserve the existing ADC/DAC/S/PDIF paths and their control/clock behaviour. A class-compliant firmware would need to preserve those paths while presenting a valid UAC1 interface.

## 3. Official updater payload and DFU clues

The community article reports that the Mac v1.43 updater's Intel and PowerPC packages contain the same 7,945-byte `firmware.bin`. It also reports that the Windows `mbx2dfu.exe` contains an identical payload at file offset `0xCB28`.

The article displays a purported SHA-256 value of only 36 hexadecimal characters:
`125ded78541ca97c483b3bfc6c9c2686797b`

That is not a valid 64-character SHA-256 digest. It must not be used for verification. The actual official packages still need to be acquired and hashed independently, without running the updater.

The Windows updater executable reportedly references `mbx2ccgp.inf` and `mbx2dfu.inf`. The author reports that the updater completed on Windows XP after the executable and required INF files were placed in the Digidesign Drivers directory. This is evidence of a dedicated DFU-related driver path, but not yet a protocol specification or proof of protected recovery.

Source: https://wave.hatenablog.com/entry/2021/09/04/080800

## 4. Firmware revision and Linux boot-ready status

The same report records:

- Firmware 1.24: the Linux boot quirk repeatedly received `0x01` and timed out instead of seeing `0x02`.
- Firmware 1.43: after update, Linux no longer timed out, registered the Mbox 2 as a 24-bit/48-kHz audio device, and exposed PCM and MIDI endpoints.
- The author includes a footnote speculating about a 1.38-and-later threshold, but does not provide a controlled 1.38 test.

Therefore the user's reported `bcdDevice 1.38` is especially relevant, but its behaviour remains unknown. We must not infer it behaves like 1.24 or 1.43.

The report supports a possible relationship between firmware revision and Linux's 18-byte boot-ready response. It does not establish that the Mavericks one-byte request behaves the same way.

## 5. Distinct boot exchanges

### Original Mavericks driver

Static disassembly of the original Mac driver shows:

| Field | Value |
|---|---:|
| `bmRequestType` | `0xC0` |
| `bRequest` | `0x85` |
| `wValue` | Boolean argument + 1 |
| `wIndex` | `0x0001` |
| `wLength` | `0x0001` |
| Retry condition | successful one-byte response `0x01` |
| Delay | 300 ms |
| Retry limit | 30 retries after initial attempt |

The routine is void-returning. A response other than `0x01` ends its loop, but the routine does not report an explicit firmware-ready Boolean.

### Linux kernel quirk

Current Linux source documents:

| Field | Value |
|---|---:|
| Configuration descriptor total length gate | 646 bytes |
| `bmRequestType` | `0xC0` |
| `bRequest` | `0x85` |
| `wValue` | `0x0001` |
| `wIndex` | `0x0000` |
| `wLength` | `0x0012` (18 bytes) |
| `0x01` | loading |
| `0x02` | ready |
| Poll delay | 500 ms |
| Maximum polls | 10 |

Source: https://kernel.googlesource.com/pub/scm/linux/kernel/git/torvalds/linux/+/23c62304dde29abe92013d85910d03a77dada35d/sound/usb/quirks.c

The shared request type/code is noteworthy, but index and response length differ. The response formats and meanings must remain separate in the code.

## 6. Linux post-ready sequence

After Linux sees `0x02`, the cited source:

1. rereads the USB device descriptor;
2. resets the active USB configuration;
3. logs the configuration descriptor length again;
4. calls `mbox2_setup_48_24_magic()`;
5. reports the device as 24-bit/48-kHz and continues audio setup.

The helper's exact static control-request tuple values are recorded in the Linux source. Their semantic interpretation should be checked against the USB Audio 1.0 specification and the original firmware before any implementation decision. This note intentionally does not recommend sending them to the physical device.

This post-ready sequence is additional context for the original driver investigation, not an instruction to reproduce Linux's configuration reset on macOS.

## 7. Pure protocol model changes

The project protocol layer now has a pure, side-effect-free Linux poll decision model:

- malformed response → malformed;
- `0x01` before the tenth completed poll → retry after the documented delay;
- `0x01` at the tenth completed poll → timeout;
- `0x02` → ready;
- any other first byte → abort as unknown.

It also records the Linux 646-byte descriptor-length gate. Tests cover the separate Mavericks and Linux request shapes and their distinct response rules.

This is a safety-oriented model of the documented protocol, not a byte-for-byte emulation of every Linux error path. In particular, the kernel source does not robustly validate every transfer result/actual length before inspecting the response buffer; our pure parser deliberately rejects short or malformed buffers.

## 8. Work decisions

### Primary driver path

- Continue analysing the Mavericks one-byte handshake and startup gates.
- Reconcile the Linux 18-byte exchange with the original disassembly, including why firmware versions may produce different ready responses.
- Treat 1.38 as unknown until evidence is obtained.
- Keep USB ownership and Core Audio publication as separate blockers.
- No additional physical requests, interface opens/changes, configuration changes, resets, re-enumeration, seize, or stopping `usbaudiod` without explicit approval.

### Secondary firmware path

- Verify exact Mbox 2 board markings and EEPROM part when hardware is available.
- Obtain official updater packages as static artifacts only; hash both Mac and Windows payloads independently.
- Identify the DFU update sequence and whether the bootloader is protected.
- Determine whether a safe original-firmware restore can be demonstrated.
- Do not write experimental firmware or attempt an update until a credible recovery method exists.

## Evidence classification

**Established from primary TI reference material:** TUSB3200 family reference designs use an internal 8051/8052, external EEPROM and SRAM-loaded application firmware; TI reference designs demonstrate USB Audio Class 1.0 capability.

**Reported by a secondary Mbox 2 investigation:** TUSB3200C and the listed Cirrus chips on the standard Mbox 2; 7,945-byte v1.43 image; DFU updater files; 1.24 `0x01` versus 1.43 `0x02` Linux boot behaviour.

**Unknown:** exact user's PCB revision and component markings; exact EEPROM part/circuit; whether 1.38 reaches Linux `0x02`; precise DFU protocol; bootloader protection and recovery; feasibility of preserving Mbox audio routing in custom UAC1 firmware.

**Not authorised:** all physical firmware updates and additional USB/hardware-changing experiments.
