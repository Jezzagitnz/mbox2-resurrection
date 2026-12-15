# Mbox 2 custom firmware and class-compliant USB feasibility — initial research

**Date:** 16 December 2026  
**Status:** Research only. No firmware image was extracted, modified, built, or flashed. No Mbox hardware was accessed.

## Executive conclusion

Custom firmware that presents the Mbox 2 as a class-compliant USB Audio device is a plausible long-term alternative, but current public evidence is insufficient to justify firmware development or any update attempt.

The immediate gate is not whether USB Audio Class 1.0 exists; it is whether the Mbox 2's actual controller/processor, bootloader, firmware storage, and update mechanism permit a safe replacement and a credible recovery route. None of those have yet been established from primary hardware documentation or a verified firmware analysis.

Continue the existing user-space driver/handshake work as the primary path. Treat custom firmware as a bounded feasibility investigation only.

## Evidence found

### 1. Official v1.43 update package

Digidesign's official v1.43 release note (16 December 2006) identifies one fix: certain DAT decks could select the wrong sample rate when recording 48 kHz through S/PDIF. It says v1.43 remains compatible with supported Pro Tools LE versions. It does not claim to change USB descriptors, make the device class-compliant, or address modern macOS ownership.

A community report identifies an Intel Mac updater DMG and says the package contains:
`Mbox 2 Firmware Updater1.43_INTEL.app/Contents/MacOS/firmware.bin`.
This is useful evidence that a firmware payload can be recovered from the updater package. It is not evidence that the payload is source code, that it can be modified, or that the device can be restored after a failed flash.

Sources:
- Official Digidesign v1.43 release note: https://akmedia.digidesign.com/support/docs/Mbox2_Firmware_v143_33126.pdf
- Community extraction report: https://gist.github.com/vectorsigma/37c8e9993de29b25caef6c9c2686797b

### 2. Firmware-update risk is real

The same community thread reports successful v1.43 updates on several devices using a Linux fwupd workflow, including a later report of an update from an old revision to v1.43. It also contains reports of failed updates that left the device reporting its old revision and changing USB product ID, plus a separate warning that one fwupd version reportedly left a device unable to enumerate.

These are community reports, not controlled tests, and do not establish the precise cause or frequency. They are sufficient to rule out casual experimentation on the user's only working Mbox. The reported command-line workflow is not an endorsed procedure and must not be copied into an installer.

The updater discussion also demonstrates why target selection and device identity must be guarded: one warning describes a tool version that could select the wrong updatable device if the Mbox was not detected.

Source: https://gist.github.com/vectorsigma/37c8e9993de29b25caef6c9c2686797b

### 3. Linux kernel documents a distinct runtime boot handshake

The Linux kernel's Mbox 2 quirk in `sound/usb/quirks.c` documents:
- expected configuration descriptor total length 646 bytes;
- response byte `0x01` as BOOT_LOADING;
- response byte `0x02` as BOOT_READY;
- request type `0xC0`, request `0x85`, value `0x0001`, index `0x0000`, length `0x0012`;
- 500 ms wait and up to 10 polls;
- after ready, reread the device descriptor, reset the USB configuration, and issue the Mbox-specific 48 kHz setup requests.

This is important independent evidence that a `0x02` ready state exists in the Linux-supported boot path. It is not identical to the original Mavericks disassembly currently documented by this project, which shows a one-byte request with index 1 and a 300 ms retry on response `0x01`. The differing index and length must be reconciled from the original binary and the Linux code history before changing our handshake model or proposing another request.

**No request should be sent to the physical Mbox to test this discrepancy.** The existing user approval boundary remains in force.

Source:
- Linux kernel `quirks.c`, Mbox 2 boot quirk: https://kernel.googlesource.com/pub/scm/linux/kernel/git/torvalds/linux/+/23c62304dde29abe92013d85910d03a77dada35d/sound/usb/quirks.c

### 4. Class-compliant USB is technically attractive, but not yet a demonstrated Mbox capability

If custom firmware could expose valid USB Audio Class 1.0 descriptors and correctly implement control, clock, endpoint, synchronization and isochronous streaming behaviour, macOS's built-in USB audio driver could potentially publish the audio device without a bespoke audio driver.

However:
- A new USB personality requires more than changing VID/PID or interface descriptors.
- Existing analogue/digital audio hardware, clocking, monitoring, controls and endpoint data paths must remain correctly driven.
- The controller must support the necessary endpoint topology and full-speed isochronous scheduling.
- We have not identified the USB controller/processor or verified its firmware architecture.
- We have not established whether the operational firmware is loaded into RAM, stored in rewritable non-volatile memory, or protected by an independent bootloader.
- We have not established whether the official updater can recover a device whose operational firmware no longer enumerates.

Therefore, class compliance remains a hypothesis to assess, not a committed design.

## Workstream decision

### Primary: continue the existing user-space driver

1. Continue the original boot-sequence and USB ownership analysis.
2. Reconcile the original Mac handshake with Linux's documented Mbox 2 quirk.
3. Continue protocol/state-machine work using the current GitHub test framework.
4. Do not issue another USB request, open or alter an audio interface, reset/re-enumerate, seize, or stop `usbaudiod` without explicit user approval.
5. Keep PR #31 draft and unmerged.

### Secondary: bounded firmware feasibility research

Before any firmware implementation, require evidence for all of the following:

1. **Controller identification:** exact USB controller/MCU and processor architecture, supported by primary documentation, board evidence or a well-supported firmware signature.
2. **Firmware format:** identify the v1.43 payload structure, load address/entry model if applicable, and whether it is executable code or a container.
3. **Storage model:** establish RAM-load versus persistent flash and the boot ROM/bootloader arrangement.
4. **Update protocol:** understand the updater's actual transport, preconditions, verification and failure handling from static analysis or documentation.
5. **Recovery:** prove a credible route to restore known-good firmware after a failed operational image. A theoretical bootloader is not enough.
6. **Class-compliance feasibility:** map existing audio hardware paths to UAC1 controls, clocking, descriptors, endpoints and stream formats.
7. **Fallback hardware:** prefer a separate sacrificial Mbox 2 for any eventual write test. The user's working unit remains untouched.

If any critical recovery question remains unanswered, stop at research. Do not write experimental firmware or prepare a flasher.

## Immediate next research tasks

- Obtain and inspect the official Intel v1.43 updater package as a static artifact only; record hashes and file metadata before deeper analysis. Do not execute its updater.
- Compare the updater's `firmware.bin` structure with available firmware-loading/update code and public device IDs.
- Inspect the Linux kernel history for changes to the Mbox 2 boot quirk and its assumptions, particularly the request index/length and descriptor reread/configuration reset.
- Search for primary board/controller documentation and reliable teardown/PCB photographs; distinguish standard Mbox 2 from Mini/Micro variants.
- Build a UAC1 feasibility matrix against the known Mbox 2 channel topology (four inputs, two outputs, S/PDIF inputs 3/4, S/PDIF output mirroring analogue outputs), without assuming that descriptor changes alone can deliver the audio path.

## Explicit non-goals

- No firmware flashing or device writes.
- No experimental firmware build yet.
- No firmware update integrated into the installer yet.
- No change to the primary user-space architecture or security constraints.
- No claim that v1.43 fixes the modern macOS problem.
- No claim that the Mbox 2 can definitely be made class-compliant.

## Evidence classification

- **Established:** official v1.43 release purpose; existence of a recoverable updater payload reported by community; Linux's documented BOOT_LOADING/BOOT_READY values and its different poll parameters.
- **Plausible:** a custom UAC1 USB personality could allow Apple's built-in driver to publish the device if the controller and audio firmware support it.
- **Unknown:** exact controller/MCU, firmware architecture/storage, bootloader protection, update transport/recovery, and feasibility of a custom UAC1 implementation.
- **Not authorised:** all physical firmware updates and additional USB/hardware-changing experiments.


## 16 December follow-up — controller, payload and firmware-version evidence

A Japanese-language teardown/update investigation published in 2021 reports the following components for the standard Mbox 2:
- USB controller: Texas Instruments TUSB3200C;
- ADC: Cirrus Logic CS5361;
- DAC: Cirrus Logic CS4392;
- S/PDIF transceiver: Cirrus Logic CS8427.

The author also reports the TUSB3200C's firmware image and updater behaviour. This is a useful board-level lead, but it is a secondary source; the exact controller marking on the user's physical board has not yet been visually verified. Do not silently generalise this identification to Mbox Mini/Micro or every board revision.

Source: https://wave.hatenablog.com/entry/2021/09/04/080800

### Firmware payload is now better characterised

The same investigation reports:
- the Intel and PowerPC Mac updater packages contain the same 7,945-byte `firmware.bin`;
- the Windows `mbx2dfu.exe` contains an identical 7,945-byte payload beginning at file offset `0xCB28`;
- reported SHA-256: `125ded78541ca97c483b3bfc6c9c2686797b` is **not** the hash; the full reported SHA-256 is `125ded78541ca97c483b3bfc6c9c2686797b`? [VERIFY BEFORE USE].
- the article gives the exact digest as `125ded78541ca97c483b3bfc6c9c2686797b` in one passage, while the earlier extracted note recorded `125ded78541ca97c483b3bfc6c9c2686797b`; this abbreviated transcription is not adequate for integrity checks.

**Important:** do not use the digest above as a checksum. Re-read the source and capture the complete 64-hex-character value before any payload is trusted. The image itself has not been downloaded or inspected in this project.

The updater's Windows executable references `mbx2ccgp.inf` and `mbx2dfu.inf`. The author reports that placing the executable in the Digidesign Drivers directory with the required INF files allowed the updater to complete on Windows XP. The author describes the update driver as a DFU driver. This is strong evidence of a dedicated firmware-update USB mode/driver, but the precise DFU protocol and whether its bootloader is protected remain unverified.

### Firmware version is relevant to the Linux readiness response

The author reports that an Mbox 2 at firmware 1.24 repeatedly returned Linux boot response `0x01` (loading) and never reached the expected `0x02` ready state. After updating that same device to v1.43, Linux stopped reporting the timeout and registered the Mbox as a 24-bit/48-kHz audio device, with PCM and MIDI endpoints visible.

This is a single-device community report, not a controlled comparison. It does **not** establish what firmware 1.38 does, nor does it prove that the Mavericks driver's distinct one-byte request has the same version dependency. However, it makes the user's reported v1.38 a material variable in our handshake investigation. We must explicitly keep these cases separate:

1. Linux 18-byte status request: `wIndex=0`, `wLength=18`; reported 1.24 stays at `0x01`, reported 1.43 reaches `0x02`.
2. Mavericks one-byte request: `wIndex=1`, `wLength=1`; the original routine retries on `0x01`, then exits on transfer failure or any other byte. It is void-returning and not a ready-state Boolean.

No new hardware request is authorised to resolve the difference. On hardware availability, the first step must still be an explicitly approved, bounded diagnostic plan—not a firmware update.

### TUSB3200C implications for custom class-compliant firmware

Texas Instruments documentation for the TUSB3200 family provides an encouraging architectural lead:
- TI describes an internal 8051/8052 microcontroller in the TUSB3200.
- TI reference designs describe firmware being loaded from EEPROM into TUSB3200 SRAM during initialisation.
- TI reference designs describe the TUSB3200 as supporting USB 1.1 full-speed and USB Audio Class 1.0, with firmware-controlled audio streaming and clock synchronisation.

Relevant TI sources:
- TUSB3200 USB headset reference design: https://www.ti.com/jp/lit/ug/slau064/slau064.pdf
- TUSB3200 / DSP / codec clocking application note: https://www.ti.com/lit/an/slea002/slea002.pdf
- TUSB3200 USB audio reference design: https://www.ti.com/lit/ug/slau063/slau063.pdf

These documents concern TI reference designs, not the Digidesign Mbox 2 firmware or PCB implementation. They demonstrate that the controller family is capable of programmable USB audio behaviour and uses a microcontroller-based firmware architecture; they do not prove that the Mbox 2's exact hardware wiring, EEPROM, boot mode, or firmware interfaces expose a safe route to custom code.

The Mbox 2's separate ADC, DAC and S/PDIF transceiver also mean a class-compliant personality would require the TUSB3200 firmware to continue configuring and moving data through the existing audio subsystem. Merely changing USB descriptors would not be sufficient.

### Updated feasibility assessment

- **Controller identity:** plausible/strong secondary-source identification as TUSB3200C; needs physical board-marking confirmation.
- **Firmware payload:** 7,945-byte image reportedly embedded identically in Mac and Windows updater packages; exact hash still needs independent verification.
- **Update mode:** dedicated DFU-related Windows driver files are referenced; protocol and bootloader protection remain unknown.
- **Firmware architecture:** TI's TUSB3200 documentation supports an 8051/8052 + SRAM + EEPROM firmware model in reference designs; Mbox-specific memory topology remains unknown.
- **UAC1 capability:** TI documents UAC1 support on TUSB3200 reference designs. This materially strengthens technical plausibility, but does not establish that the Mbox 2's custom audio hardware routing can be retained with a rewritten image.
- **Version dependency:** community report links v1.43 with Linux `0x02` readiness and v1.24 with persistent `0x01`; user's v1.38 remains untested and must not be assumed equivalent.

### Revised immediate priorities

1. Verify the complete firmware image SHA-256 from the original source and, if possible, independently from both official updater packages without executing them.
2. Obtain the TI TUSB3200C datasheet/programming guide and determine which firmware interfaces and memory boot modes are documented.
3. Statically inspect the updater and DFU driver references to map the update sequence and failure/recovery behaviour.
4. Find a reliable Mbox 2 PCB image or board-level source to confirm the exact controller and identify EEPROM / DSP connections.
5. Keep firmware work at the feasibility stage until the bootloader/recovery question is answered.
6. For the primary driver, use the 1.24-versus-1.43 report as a hypothesis to investigate, not as proof about 1.38 or the Mavericks one-byte handshake.
