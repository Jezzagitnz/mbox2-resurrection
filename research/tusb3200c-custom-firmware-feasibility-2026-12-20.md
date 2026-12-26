# TUSB3200C firmware architecture: custom-firmware feasibility note

Date: 2026-12-20

## Scope and priority

This is a small fallback-feasibility investigation only. The active project priority remains the native macOS initialisation, interface ownership and CoreAudio stream-publication path. No firmware has been modified and no hardware has been contacted.

## 1. Hardware identification: plausible, not yet board-verified

Community hardware reports identify the Mbox 2 USB controller as Texas Instruments TUSB3200C and the EEPROM as a 24LC64:
- https://wave.hatenablog.com/entry/2021/09/04/080800
- https://groupdiy.com/threads/opening-an-mbox-ii.41853/
- https://gist.github.com/vectorsigma/37c8e9993de29b25caef6c9c2686797b

The same community material identifies the audio conversion chain as Cirrus Logic CS5361 ADC, CS4392 DAC and CS8427 S/PDIF transceiver:
- https://groupdiy.com/threads/digidesign-mbox-2-mods.51554/

These identifications should be treated as leads until checked against legible photographs or a board inspection of the user's exact hardware revision.

## 2. TI's TUSB3200 data manual materially improves feasibility understanding

TI's TUSB3200 data manual (SLAS240, October 1999):
https://www.keil.com/dd/docs/datashts/ti/tusb3200.pdf

Relevant documented capabilities:

- The controller contains a standard 8052 MCU core.
- It has a 4 KiB boot ROM and 8 KiB application program RAM.
- At power-on, the boot ROM loads application code from an external serial EEPROM over I2C into the 8 KiB code RAM.
- The application firmware controls USB connection/enumeration and handles USB control, interrupt and bulk transfers.
- USB endpoints are configured by the application MCU using endpoint-configuration blocks in on-chip RAM.
- It supports USB Audio Class 1.0, full-speed isochronous transfers, asynchronous/synchronous/adaptive modes and an adaptive clock generator.
- Four DMA channels connect USB isochronous endpoints to the codec port; each DMA channel supports one USB isochronous endpoint.
- The codec port supports AC'97 and multiple I2S modes. In I2S mode, the documented interface supports combinations of up to four DACs and/or three ADCs.

Useful data-manual sections:
- Introduction and feature list: pages 1-1 to 1-2.
- Boot and EEPROM loading: section 2.2.2, pages 2-4 to 2-5.
- USB enumeration: section 2.2.3, page 2-5.
- DMA and codec port: sections 2.2.12–2.2.13.
- USB endpoint configuration blocks: section 2.1.11 and Appendix A.4.

## 3. EEPROM image format is documented

The TUSB3200 boot loader supports 24C32 and 24C64 serial EEPROMs. The documented header contains:
- signature `0x04513200`;
- header size and format version;
- EEPROM type (`0x0A` for 24C64);
- data type (`0x01` for application code);
- payload size;
- checksum;
- payload.

Application code is stored as a continuous binary image mapped to MCU program memory. TI documents a utility that converts Intel HEX input into the binary image and appends the header. USB device information (VID/PID and optional manufacturer/product strings) is a separate EEPROM data type.

The boot ROM reads the EEPROM and loads the application before the application firmware connects the USB pull-up and enumerates. This gives a clear static-analysis target for the official Mbox firmware image: check whether it follows the TI header format, identify payload size/checksum, and test whether the application payload resembles 8052 code.

## 4. Implications for a possible replacement

If the Mbox board does use this controller and EEPROM as reported, the USB Audio descriptors and endpoint setup are likely under application-firmware control rather than being permanently fixed in a standalone USB interface chip. TI explicitly documents that the application MCU configures endpoint blocks.

This makes a replacement UAC1 firmware technically plausible in principle:
- preserve the existing VID/PID and device identity if desired;
- configure a conventional UAC1 AudioControl/AudioStreaming function;
- keep two-channel playback and both two-channel capture endpoints;
- preserve packed 24-bit PCM and the existing converter/DSP signal paths;
- make the clock/synchronisation model truthful and unambiguous;
- initialise codecs and clocking before connecting the USB pull-up, so the host sees a ready device.

The TUSB3200's four DMA channels are sufficient in principle for the three principal concurrent audio endpoints used by the normal Mbox 2 path (one playback plus two capture endpoints). This is a capability observation, not proof that the board's codec-port wiring or firmware configuration supports the required routing without further work.

## 5. Existing open-source TUSB3200A firmware is a useful reference, not a port

A public project already demonstrates replacement firmware for the **Mbox 2 Mini**:
https://github.com/ItsMeATaco/mbox2-mini-open-firmware

Its README and source establish that:
- it targets the Mini's TI TUSB3200A and writes the EEPROM-loaded 8052 application;
- firmware is written in C and built with SDCC 4.5.0;
- it presents a USB Audio Class 1.0 device to the operating system's built-in audio driver;
- its first install backs up and verifies the EEPROM, and subsequent firmware updates can be made over USB;
- the repository contains descriptor handling, codec-port/DMA setup, converter control, and a complete TI EEPROM-image builder.

This is significant proof that the TUSB3200 family can run a community-developed class-compliant replacement. It also has an explicit and important limitation: the author says the **full-size Mbox 2 and Mbox 2 Pro are different hardware and are not supported**. The Mini firmware exposes 24-bit playback but only 16-bit recording. Its source attributes the capture limitation to TUSB3200A byte-order/capture-DMA behaviour: 3- and 4-byte captures are corrupted with the byte-order mode required by playback.

Therefore:
- this project is a valuable reference for TI register programming, SDCC build setup, USB descriptors, UAC1 control handling, EEPROM image construction and safe read-back/verify practices;
- it is not a ready-made firmware image for the standard Mbox 2;
- its 16-bit-only capture result is unacceptable for our target and must not be inherited;
- we must determine whether the full-size unit's reported TUSB3200C revision differs from the Mini's TUSB3200A, and whether its three principal audio endpoints can be routed with true 24-bit capture using the actual board wiring and available DMA channels.

Sources:
- Project README and build notes: https://github.com/ItsMeATaco/mbox2-mini-open-firmware
- Firmware audio implementation: https://github.com/ItsMeATaco/mbox2-mini-open-firmware/blob/main/firmware/src/audio.c
- Firmware descriptors: https://github.com/ItsMeATaco/mbox2-mini-open-firmware/blob/main/firmware/src/descriptors.c


## 6. What the Mini firmware teaches us about 24-bit capture

The Mbox 2 Mini open-firmware project is unusually useful because it includes measured codec-port/DMA experiments, not just a class-compliant descriptor example:
https://github.com/ItsMeATaco/mbox2-mini-open-firmware/blob/main/firmware/src/audio.c

Its author reports that the TUSB3200A's global codec-port byte-order mode (`BYOR`) works for 24-bit playback but corrupts 3- and 4-byte capture samples. The Mini firmware therefore configures 2-byte capture slots and exposes 16-bit recording, while retaining 24-bit playback. It also measures that one capture DMA channel produces corrupted samples while other DMA channels deliver whole samples, and selects a working channel/slot configuration for the Mini board.

The original full-size Mbox 2 driver, however, demonstrably receives packed 24-bit big-endian samples from both capture endpoints `0x85` and `0x86`, then converts them with `_ConvertSInt24BEToFloat32`. This is strong evidence that the full-size unit's original hardware/firmware configuration supports native 24-bit capture, unlike the Mini replacement's current implementation.

### Byte order is the actual class-compliance gate

The Mini firmware source is more specific than the README summary:

- With `BYOR` enabled, 3- and 4-byte capture samples are corrupted (the source reports repeated bytes).
- With `BYOR` disabled, complete 24-bit samples are present, but in big-endian order.
- The Mini firmware therefore chooses 16-bit capture, where its byte-reversal path works, to remain compatible with the operating system's standard USB Audio Class PCM path.

This distinction matters: the evidence does **not** show that the TUSB3200A cannot capture 24-bit audio at all. It shows that the tested DMA/codec-port path could not produce the byte order required by that project's target host-driver path when `BYOR` was enabled. With `BYOR` disabled, complete big-endian S24 samples are available. The standard Mbox 2's original host driver explicitly converts S24BE from both capture endpoints, so its established proprietary path is built around the big-endian result.

The earlier assumption that every USB Audio Class host necessarily requires little-endian S24 is too strong. The USB Audio format descriptor does not contain a byte-order flag, and Linux's M-Audio Audiophile USB support explicitly exposes its 24-bit mode as packed `S24_3BE` through a device-specific quirk. That proves a host driver can support big-endian USB audio streams, but it does **not** prove Apple's generic `usbaudiod` handles the Mbox 2's S24BE data correctly. The exact macOS class-driver interpretation remains unresolved.

For a class-compliant replacement on the standard Mbox 2, the critical question is therefore whether the reported TUSB3200C revision can produce the byte order that Apple's built-in driver correctly interprets, or whether the existing S24BE stream can be made acceptable through a supported descriptor/profile. A custom driver can consume S24BE, but that returns us to the separate macOS driver/ownership problem rather than the preferred built-in class-driver route.

The TI manual documents `BYOR` as reversing each sample while moving data to or from endpoint buffers, but the Mini author's measured capture behaviour is not described as a TI erratum. Do not generalise the TUSB3200A result to the full-size TUSB3200C without evidence; equally, do not assume the C revision fixes it. This is the decisive firmware feasibility question.

The older TUSB3200 data manual (SLAS240) also documents the same `BYOR` byte-reversal control bit as the later TUSB3200A manual. The existence of that bit alone does not explain the Mini's measured capture corruption, nor does it prove that the full-size controller revision is immune. We must not assume that the Mini's 16-bit limitation applies to the full-size Mbox 2, but equally must not assume a replacement can obtain 24-bit capture merely by copying the Mini's firmware architecture.

A future full-size firmware prototype would need to preserve the known original 24-bit capture mapping and prove, with captured sample patterns, that both DMA paths deliver correct packed samples simultaneously with 24-bit playback. This is a hard acceptance criterion, not a later enhancement.

## 7. Major constraints and risks

- **Very small program space:** only 8 KiB of application code RAM is documented. A complete replacement must fit this limit, including USB class handling, codec control, clocking and all required device behaviour.
- **No known source code:** the original application firmware appears to be proprietary; the 1.43 image still needs static extraction and analysis.
- **EEPROM is also the boot source:** a bad image or incorrect header/checksum could prevent the controller from loading its application.
- **Recovery is not yet established:** the boot ROM may offer a recovery path, but we have not proven how to reach it on the Mbox board or whether the EEPROM can be rewritten in-circuit without desoldering.
- **Board revisions may differ:** chip and EEPROM markings must be confirmed on the exact target unit before any future plan.
- **Signal path is not yet mapped:** the CS5361, CS4392 and CS8427 connections, I2S/AC'97 mode, GPIO reset/mute lines and clock relationships must be recovered from schematics, photos or board traces.

A public Mbox 2 firmware-update discussion reports that at least one bricked-device recovery required removing the 24LC64 EEPROM and programming it externally. This is anecdotal, but it reinforces that firmware writing must remain a last resort and must not be attempted without a verified recovery method.


## 7. First-install path is a major practical risk

The Mbox 2 Mini project does not replace stock Avid firmware through an ordinary USB firmware-update request. Its README states that the initial install requires direct access to the EEPROM over I²C using a Raspberry Pi and two wires soldered to the EEPROM's SDA/SCL pins. The installer backs up the full EEPROM twice, checks that the reads match, writes the new image and verifies it. Only after the open firmware is running can subsequent updates be performed over USB.

This matters for our fallback because the standard Mbox 2's original boot/update path is not yet proven to accept a custom image. If its EEPROM and controller arrangement match the reported TUSB3200C/24LC64 design, an external EEPROM programmer or carefully controlled I²C access may be needed for the first installation. That would involve opening the interface and soldering to fine-pitch pins; it is a materially higher-risk operation than the current software-only investigation.

The Mini project's recovery story is also specific to its board: when the TUSB controller appears in TI boot mode (USB ID 0451:3200), the EEPROM can be rewritten using the wired Pi procedure. We have not established that the full-size Mbox 2 exposes the same recovery behaviour or that its board can be recovered without desoldering the EEPROM.

No such hardware procedure is recommended or authorised. Before any future firmware experiment, the exact controller/EEPROM markings, full EEPROM backup procedure, verified original-image restore, boot-ROM recovery path and independent external programmer must all be established for the full-size board.

## 8. Next small fallback research steps

1. Obtain and statically inspect the official 1.43 `firmware.bin`; look for the TI header signature, payload length, checksum and 8052 code.
2. Identify whether the firmware image contains the application only or also any descriptor/USB identity blocks.
3. Locate the TI TUSB3200 development kit documentation and example firmware/toolchain to estimate how much of a UAC1 implementation can be reused.
4. Find clear board photographs showing the TUSB3200C and 24LC64 markings, and check for any board-revision differences.
5. Map the codec and transceiver control connections only after the main macOS driver investigation has exhausted its lower-risk options.

No firmware write, EEPROM access, hardware reset or device state change is authorised or proposed by this note.


## 9. Additional fallback: vendor-specific audio interface descriptors

A new community reference changes the fallback options. The independent [Line 6 user-space CoreAudio driver](https://github.com/pbannykh/line6-coreaudio) demonstrates a Rust/libusb daemon feeding a C AudioServerPlugIn through POSIX shared memory, with no kernel extension or DriverKit extension. Its POD X3 devices identify as vendor-specific USB class `0xFF`, rather than USB Audio Class. The macOS libusb backend claims interfaces through ordinary `USBInterfaceOpen()`, not `USBInterfaceOpenSeize()` (source: https://github.com/libusb/libusb/blob/c7be61aac7ffab55b036bc93e2c27ea52a224d9e/libusb/os/darwin_usb.c).

The Mbox 2 currently presents Audio Control interface 1 and Audio Streaming interfaces 2–5 as class `0x01`; modern macOS attaches `usbaudiod` to those interfaces. Interface 6 is already vendor-specific. This raises a potentially simpler custom-firmware option than rewriting the entire audio function as UAC1:

- Preserve the existing Mbox 2 VID/PID, interface numbers, endpoints, alternate settings, vendor controls and packed S24BE audio protocol.
- Reclassify interfaces 1–5 as vendor-specific (`0xFF`) at the interface-descriptor level, with a coherent descriptor tree.
- Let a user-space daemon own the audio interfaces through ordinary USB opens and implement the already-reconstructed Mbox 2 transport.
- Use a separate AudioServerPlugIn plus the existing shared-memory/float32 architecture to publish four input channels and two output channels.

If macOS matches the class driver by interface class as expected, this could stop `usbaudiod` from binding and avoid the codeless dext needed only to inhibit Apple's built-in USB audio class driver. It would also let our engine consume the original big-endian S24 data directly, rather than requiring Apple's historical generic little-endian PCM path to accept it.

This is a **hypothesis** only. We must still determine whether modern `usbaudiod` has VID/PID or other matching rules that would bind despite a vendor-specific interface class, whether the class-specific descriptor records can remain or must be replaced, and whether the TUSB3200C firmware generates descriptors from modifiable EEPROM/application data. The full-size board's verified EEPROM backup, restore and boot-ROM recovery path are still prerequisites; no firmware write is proposed.

The Line 6 project is input-only and sends silence on OUT because its POD X3 hardware specifically requires that to clock capture. Neither detail should be copied: the Mbox 2 requires 4-in/2-out and has its own AsyncWrite playback/feedback design. The Line 6 plug-in's free-running host clock also drifts; our ABI v2 hardware sample-time/host-time mapping remains preferable.

This alternative remains a small fallback feasibility investigation. The primary plan remains ordinary ownership diagnostics on the current firmware, followed by the separately approved no-match handoff if needed. No firmware or EEPROM operation is authorised by this note.

Reference note: `research/line6-coreaudio-reference-2026-12-24.md`.
