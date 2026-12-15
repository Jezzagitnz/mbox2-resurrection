# TUSB3200 vs TUSB3200A: register, boot and codec-port comparison

**Research date:** 16 December 2026  
**Sources:** TI TUSB3200 Data Manual SLAS240 (October 1999) and TI TUSB3200A Data Manual SLES018 (2001; later revision represented by the available copy).  
**Scope:** document-level static comparison only. No device access, firmware execution, EEPROM operation or hardware experiment.

## Executive result

The two manuals show a much closer architectural/register-level relationship than the part-number distinction alone might suggest:

- Both describe the same 8052-based controller architecture, 4 KiB boot ROM, 8 KiB application code RAM, USB endpoint/buffer memory layout, four DMA channels, adaptive clock generator, codec-port block and I2C interface.
- The documented memory-mapped register address map is the same across the two manuals.
- The EEPROM boot header format is the same 12-byte format, including signature `0x04513200`, header/version/type fields, payload length and payload checksum.
- The codec-port mode encoding is the same. Critically, mode 6 provides **one serial data output and three serial data inputs**, which is an exact *controller capability match* for the candidate standard Mbox 2 topology of one stereo playback serial stream plus two stereo capture serial streams.
- There is at least one explicit default/revision difference: the MEMCFG revision field defaults to `0000b` in the TUSB3200 manual and `0001b` in the TUSB3200A manual. This is evidence that the manuals describe distinct silicon revisions, not interchangeable labels.

**Assessment:** this is now a credible source-porting lead, not evidence that a TUSB3200A binary can safely run on TUSB3200C. Shared documented register layout and boot-image format reduce uncertainty, but do not settle boot-ROM implementation, undocumented behaviour, silicon errata, timing margins, electrical differences or the Mbox board's actual connections.

## 1. Boot ROM and EEPROM image format

Both manuals describe the same startup sequence:

1. Power-on reset starts the 8052 from a 4 KiB boot ROM.
2. The boot loader reads application code from an external serial EEPROM over I2C.
3. It loads the application into 8 KiB code RAM.
4. The controller remains disconnected from USB during the download.
5. The application is responsible for connecting to USB; the device then enumerates using VID/PID information in the application/EEPROM data.

Both manuals document the same 12-byte EEPROM header:

| Offset | Size | Meaning | Documented value/interpretation |
|---:|---:|---|---|
| 0 | 4 | Signature | `0x04513200` |
| 4 | 1 | Header size | Header size |
| 5 | 1 | Version | Header version |
| 6 | 1 | EEPROM type | `0x09` = 24C32; `0x0A` = 24C64 |
| 7 | 1 | Data type | `0x01` = application code |
| 8 | 2 | Payload size | Payload length only |
| 10 | 2 | Checksum | Checksum of payload |
| 12 | — | Payload | Application image |

Both manuals also describe the application code as a continuous binary image mapped from program address zero. They describe optional USB device information containing VID/PID and optional manufacturer/product strings.

**Important limit:** matching documented header fields do not establish that the Mbox 2 EEPROM contains this format, that its reported EEPROM part is wired to this controller, or that an updater's payload is a complete EEPROM image rather than a transport/update payload. No image is to be written based on this comparison.

## 2. Memory map and register addresses

The memory maps in the two manuals align:

- 8 KiB code RAM at program addresses `0000h–1FFFh`.
- 4 KiB boot ROM mapped at `8000h–8FFFh` in normal mode (and the boot-loader-mode mapping is documented separately).
- USB endpoint configuration and buffer region at `F800h–FFAFh`.
- 80 bytes of memory-mapped registers at `FFB0h–FFFFh`.
- 16 endpoint configuration blocks (8 IN and 8 OUT), with the endpoint data/setup buffers in the same documented region.

The documented register address table also aligns, including:

- USB control/status and frame registers: `FFFFh–FFFAh`.
- Four DMA channel register triplets: `FFF9h–FFE8h`.
- Adaptive clock generator: `FFE7h–FFE1h`.
- Codec-port configuration/control/data/valid-slot registers: `FFE0h–FFD7h`.
- I2C registers: `FFC3h–FFC0h`.
- PWM and interrupt/global/memory configuration registers: `FFBFh–FFB0h`.

This is a meaningful positive result for source-level portability: code written against these documented addresses is not immediately blocked by a different public register map.

It is not yet a complete register-by-register equivalence proof. The individual bit descriptions, reserved bits, reset values, access restrictions and timing specifications still need a systematic diff, and the TUSB3200A manual copy available for this pass is not guaranteed to be the exact revision used by the Mini firmware author.

## 3. Codec-port modes: the key topology result

Both manuals give the same codec-port mode selection in CPTCNF1:

| MODE | Codec-port mode |
|---:|---|
| 0 | General-purpose |
| 1 | AIC |
| 2 | AC'97 1.x |
| 3 | AC'97 2.x |
| 4 | I2S: 3 serial outputs, 1 serial input |
| 5 | I2S: 2 serial outputs, 2 serial inputs |
| 6 | I2S: 1 serial output, 3 serial inputs |
| 7 | I2S: 4 serial outputs, no serial inputs |

Both manuals also define the same 8/16/18/20/24/32-bit time-slot choices and the same broad codec-port timing/configuration register family.

For the proposed standard Mbox 2 map:

- one TUSB serial output → CS4392 stereo playback;
- one TUSB serial input → CS5361 stereo analog capture;
- one TUSB serial input → CS8427 stereo S/PDIF receive capture.

Mode 6 is therefore the exact mode worth investigating first **if** board-level tracing confirms those three serial connections and compatible clocking. It is not yet proof that the board uses mode 6, or that the CS8427 receiver is actually connected to a separate codec-port input.

The 4-in/2-out logical device topology is preserved; this does not imply an extra independent S/PDIF playback stream.

## 4. DMA and endpoint architecture

Both manuals document four DMA channels, with three registers per channel and time-slot assignment. The controller also has endpoint configuration blocks and buffer memory with the same stated layout.

A three-stream design (one playback stream, two capture streams) is therefore within the documented *count* of DMA channels. That count alone does not establish a valid USB schedule. Endpoint directions, packet sizes, synchronization/feedback, per-frame buffer limits and the full-speed periodic bandwidth budget must still be checked against the actual descriptors and firmware.

## 5. Explicit revision difference found

The MEMCFG register is at `FFB0h` in both manuals. Its bit layout is documented similarly, but the reset/default value of the four-bit IC revision field differs:

- TUSB3200 manual: revision field default `0000b`.
- TUSB3200A manual: revision field default `0001b`.

The manuals also identify the device names separately throughout. This confirms that common register addresses and image-header format must not be treated as proof of identical silicon. Firmware that reads the revision field, relies on reset defaults, or depends on undocumented timing/errata may need conditional handling.

## 6. What this changes in the feasibility decision

**Raised confidence:** a standard Mbox 2 class-compliant firmware design is more plausible at the controller architecture level. In particular, the same documented codec-port mode 6 supports the required one-output/three-input serial arrangement, and the same register address map and EEPROM header make a source-level port a reasonable research direction.

**Still unresolved:**

1. Exact TUSB3200C silicon revision and whether the component identification on the standard Mbox 2 is correct.
2. Full bit-level differences across the USB, DMA, ACG, codec-port, I2C and memory-configuration registers.
3. Boot-ROM differences, EEPROM timing/ACK behaviour, checksum algorithm details, startup timeout behaviour and any silicon errata.
4. Exact standard Mbox 2 PCB routing, clock master/slave arrangement, reset sequencing and CS8427 serial-data connection.
5. A verified read-back and restore procedure on a separate test unit, plus a non-destructive recovery route.

## 7. Next research steps

1. Extract and diff the full register descriptions and electrical/timing tables from SLAS240 and SLES018, not just the address tables.
2. Review the TI TUSB3200EVM2 schematic and firmware setup as a reference for mode 6 / multi-input codec-port programming; do not treat its board as an Mbox schematic.
3. Find higher-quality standard Mbox 2 PCB evidence to confirm controller, EEPROM, codec and clock/reset wiring.
4. Continue static analysis of the official Digidesign updater and payload only after obtaining authentic packages. Do not execute the updater or issue DFU/EEPROM writes.
5. Keep the original user-space driver path active as the primary solution. Firmware remains a parallel, research-only alternative.

## Safety boundary

No firmware was executed, built for the device, or flashed. No USB vendor requests, EEPROM reads/writes, resets, bootloader-entry experiments, chip removal or soldering were performed. The user's working firmware-1.38 unit remains excluded from experimentation.



## 8. Mode 6 pin-level mapping and codec-control bus

The full terminal-assignment table is more useful than the mode count alone. In I2S mode 6, the TUSB3200/TUSB3200A manual assigns:

| TUSB pin | Pin number | Mode 6 function |
|---|---:|---|
| CSYNC | 35 | LRCK output |
| CSCLK | 34 | SCLK output |
| CDATO | 36 | SDOUT1 output |
| CDATI | 38 | SDIN1 input |
| CRESET | 39 | SDIN2 input |
| CSCHNE | 40 | SDIN3 input |

This means mode 6 consumes the three pins otherwise named CRESET and CSCHNE as audio data inputs. A board using mode 6 cannot simultaneously use those same pins as independent reset/chip-enable controls in their ordinary roles. That makes PCB-level tracing of pins 38–40 especially important before assigning CS5361 and CS8427 to SDIN1/2/3.

The I2S interface uses two time slots per frame (left and right), with the manuals recommending 32 SCLK cycles per slot (64 × sample-rate overall). At 48 kHz, that is 3.072 MHz SCLK. Each SDIN/SDOUT has a 24-bit transmit/receive shift register, supporting 16/18/20/24-bit transfers. The documented clocking therefore accommodates 24-bit serial audio at the target 48 kHz rate.

Both manuals also describe the controller's I2C interface as **master-only**, supporting 100 kbit/s and 400 kbit/s, with no multi-master arbitration or clock-stretch/wait-state insertion. It can control codec registers and read/write EEPROM. If the standard Mbox 2 uses this arrangement, the TUSB3200 firmware would own the I2C transactions to the external codecs; it would not be a passive I2C target.

**Board-level questions now sharpened:**
- Is TUSB pin 38 wired to the CS5361 or CS8427 serial data output?
- Is pin 39 wired to the other capture source, despite its CRESET name?
- Is pin 40 wired to the remaining serial capture source, despite its CSCHNE name?
- Are LRCK/SCLK from pins 35/34 shared by both capture converters and the playback DAC?
- Which device provides/receives MCLK, and how does the CS8427 recovered clock enter the TUSB/codec clock domain?
- Are all three codec control interfaces on the TUSB I2C bus, and what are their addresses/reset defaults?

The pin table is documented capability, not evidence of the Mbox 2's actual PCB netlist.
