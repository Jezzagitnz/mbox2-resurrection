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
