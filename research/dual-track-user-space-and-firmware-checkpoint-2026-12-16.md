# Mbox 2 dual-track research checkpoint — 16 December 2026

**Primary track:** modern macOS user-space boot/control and Core Audio compatibility.  
**Secondary track:** firmware feasibility and possible USB Audio Class 1.0 personality.  
**Target:** standard Digidesign Mbox 2, VID `0x0dba`, PID `0x3000`, reported firmware revision 1.38.  
**Status:** static GitHub research only. No hardware accessed and no firmware or USB writes performed.

## Executive decision

Keep the user-space path as the active priority. Preserve a small, bounded firmware investigation so its evidence and open questions remain available, but do not begin firmware development or update preparation.

The two paths address different obstacles:

- **User-space path:** determine whether the existing Mbox firmware can be brought to a valid operating state on modern macOS without taking ownership of Apple's audio interfaces, then establish whether usable Core Audio streams can be published.
- **Firmware path:** determine whether the TUSB3200-based design can safely support a replacement firmware that presents a standard USB Audio Class 1.0 interface, and whether a failed update can be recovered.

Neither path is proven yet. Firmware is a credible contingency, not the current implementation plan.

## Track A — user-space (primary)

### Current evidence

1. The Mbox is already enumerated by macOS; discovery, descriptor capture and ordinary interface-6 descriptor access are not the outstanding milestones.
2. Historical evidence associates interfaces 1–5, including audio interfaces 2, 4 and 5, with Apple's `usbaudiod`.
3. The existing read-only Core Audio inventory previously found no usable formats/channels. A fresh inventory on the M1 Pro is still pending.
4. The original Mavericks driver sequence is substantially reconstructed, but its firmware poll returning byte `0x01` is not proof that initialisation completed.
5. The Linux driver has an independent Mbox-specific boot path. Its status poll uses the same request pair as the Mac path, but a different index and transfer length.

### Most important protocol reconciliation

Linux `snd_usb_mbox2_boot_quirk()` calls `snd_usb_ctl_msg()` with arguments that resolve to:

- `bmRequestType = 0xC0`
- `bRequest = 0x85`
- `wValue = 0x0001`
- `wIndex = 0x0000`
- `wLength = 18`

The original Mavericks disassembly documents the same `C0/85` request pair, but:

- `wValue = bool + 1` (1 or 2)
- `wIndex = 0x0001`
- `wLength = 1`

Linux interprets response byte `0x01` as BOOT_LOADING and `0x02` as BOOT_READY. The Mac routine retries on `0x01`, but is void-returning and its caller continues to later gates; therefore the Mac poll is not a success Boolean.

This makes the two transactions plausibly related stages or modes of one device-specific protocol. Their differing index, length and value mean they must not be treated as interchangeable. The next useful work is static caller/context analysis: establish whether the Mac's one-byte poll is a separate post-load handshake, what index 0 versus 1 selects, and how the device revision affects the result.

Linux proceeds after its ready response by rereading descriptors, resetting configuration and sending 48 kHz class requests. Those are state-changing operations and must not be copied into the modern macOS path under current approval boundaries.

### macOS ownership question

Apple's IOUSBLib implementation shows ordinary `USBDeviceOpen(false)` as a device-user-client open distinct from an interface open. Device-recipient control requests are subsequently sent through the device user client/endpoint zero. This supports investigating a narrowly scoped device-level control path without claiming audio-interface ownership.

It does **not** prove that a control request will be permitted or harmless while `usbaudiod` owns audio interfaces. The device-level open previously succeeded for a bounded descriptor operation, but the control-request coexistence and actual Mbox boot effect remain unproven. Do not infer that interface 6 access grants access to isochronous endpoints on interfaces 2, 4 or 5.

### Next user-space research tasks

1. Compare the full Linux boot quirk and its history against the original Mac call graph, preserving the helper argument order.
2. Trace the original Mac handshake caller, state variable and subsequent engine-creation gates; specifically distinguish the one-byte poll from any separate `DigiHandshake::Do()` path.
3. Inspect the companion `DigidesignMbox2Boot.kext` static evidence and identify its actual role before assuming it is an omitted boot stage.
4. Continue the read-only Core Audio and IORegistry evidence plan; when the Mac is available, run the corrected Core Audio inventory and preserve its raw output and SHA-256 in GitHub plus an independent archive.
5. Keep the no-seize, no-interface-open, no-`usbaudiod`-eviction, no-DriverKit/dext and normal-SIP constraints intact.

## Track B — firmware / class-compliant (secondary)

### Why it remains worth preserving

- The official Digidesign v1.43 updater release note confirms an official firmware release and its compatibility intent, but does not claim to make the Mbox class-compliant.
- A community extraction report identifies a 7,945-byte `firmware.bin` embedded in the Intel Mac updater and reports the same payload in other updater packages. The project has not independently extracted or hashed the payload.
- A 2021 teardown/update investigation identifies the standard Mbox 2 USB controller as TI TUSB3200C and reports ADC/DAC/S/PDIF components. This remains secondary evidence until the actual target board marking is confirmed.
- TI TUSB3200 reference designs document an 8051/8052-class programmable controller architecture and USB Audio Class 1.0 reference implementations. This strengthens technical plausibility, but does not prove that Digidesign's board wiring, firmware, clocks or audio routing can support a replacement personality.
- Community reports describe updating devices to v1.43 and improved Linux readiness. These are not controlled tests and do not establish what the user's reported v1.38 does.

### Firmware questions still open

1. Confirm the exact controller marking and board revision on a standard Mbox 2.
2. Obtain and statically inspect the official Intel updater package; calculate a real SHA-256 from the payload. A malformed/incomplete digest in a secondary source must not be trusted.
3. Identify the payload format, memory map and whether it is executable firmware, a container or another format.
4. Determine the actual update transport and bootloader behaviour from the updater and DFU-related driver references.
5. Establish whether a protected recovery loader exists and whether recovery is possible if the operational image fails to enumerate.
6. Map the TUSB3200C, CS5361 ADC, CS4392 DAC and CS8427 S/PDIF subsystem into a possible UAC1 design, including clocking, endpoint topology, analogue monitoring and the 4-in/2-out requirement.
7. Assess whether the firmware can preserve the Mbox's existing analogue and digital routing rather than merely presenting plausible USB descriptors.

### Firmware stop conditions

- No firmware flashing, EEPROM writes, bootloader commands, firmware upload, updater execution or experimental image build.
- No update attempt on the user's working Mbox.
- No assumption that v1.43 solves modern macOS compatibility.
- No class-compliant claim based on descriptor changes alone.
- Do not advance beyond static feasibility unless recovery is demonstrated on paper and a separate sacrificial device is available for any eventual approved test.

## Evidence and preservation rules

- Preserve raw updater payloads, descriptor captures, logs and analysis in GitHub; do not leave sole copies in `/tmp` or build directories.
- Keep a second independent archive copy for significant raw research, verify byte size and SHA-256, and confirm the committed artifact can be retrieved.
- Label observed facts, source-derived interpretations, hypotheses and unknowns separately.
- Do not publish proprietary raw disassembly; commit reviewed interpretations and non-proprietary evidence tables only.

## Current priority split

- **User-space: about 85% of research effort.** Resolve the boot-state/caller ambiguity, then determine the supported control/audio-publication boundary.
- **Firmware: about 15% of research effort.** Preserve and tighten the controller, payload, update-protocol and recovery evidence. No implementation work.

## Key sources

- Linux Mbox 2 boot quirk: https://github.com/torvalds/linux/blob/master/sound/usb/quirks.c
- Linux Mbox 2 USB audio quirk table: https://github.com/torvalds/linux/blob/master/sound/usb/quirks-table.h
- Official Digidesign v1.43 release note: https://akmedia.digidesign.com/support/docs/Mbox2_Firmware_v143_33126.pdf
- Community updater/payload reports: https://gist.github.com/vectorsigma/37c8e9993de29b25caef6c9c2686797b
- TI TUSB3200 USB audio reference design: https://www.ti.com/lit/ug/slau063/slau063.pdf
- TI TUSB3200 headset reference design: https://www.ti.com/jp/lit/ug/slau064/slau064.pdf
- Existing project analysis: `research/firmware-and-class-compliant-feasibility-2026-12-16.md`
- Existing modern boot gap analysis: `research/modern-macos-boot-reconstruction-gap-analysis-2026-12-16.md`

**Safety statement:** This checkpoint records source analysis only. No physical Mbox request, interface operation, firmware update or hardware state change was performed.


## 16 December follow-up — additional static-source conclusions

### A1. Linux's exact post-ready sequence is now confirmed

The current upstream `snd_usb_mbox2_boot_quirk()` source confirms that after the 18-byte `C0/85` poll reaches response `0x02`, Linux:
1. rereads the USB device descriptor;
2. copies the refreshed descriptor into the host's device record (subject to its configuration-count check);
3. calls `usb_reset_configuration()`;
4. issues three 3-byte class requests associated with endpoint indices `0x85`, `0x86` and `0x03`, selecting 48 kHz;
5. reports the standard Mbox 2 as 24-bit / 48 kHz.

This is a static source fact, not an instruction to reproduce the sequence on macOS. In particular, the configuration reset and class writes remain outside the approved modern-host test boundary.

### A2. The separate `DigiHandshake::Do()` path is not currently evidence of another USB boot stage

The existing 25 November static-analysis record says the `LatencyProfiler` property handler calls `DigiHandshake::Do(int)`. The inspected `Do` routine performs stage-dependent integer arithmetic and does not itself issue a USB request. Its exact property semantics remain incompletely understood, but it should not be treated as a second firmware-loading or USB handshake stage unless a separate caller proves that relationship.

This narrows the main boot question: prioritise the actual `FirmwareHandshake(false)` caller and its response/state handling, rather than spending time assuming the five-stage `DigiHandshake::Do()` routine performs USB I/O.

### B1. TUSB3200C versus TUSB3200A: firmware porting is not a safe assumption

The firmware parallel branch contains a detailed controller comparison. The reported standard Mbox 2 controller is TUSB3200C; the public Mbox 2 Mini firmware targets TUSB3200A. TI publishes distinct manuals for these variants. Their broad architecture is similar, but binary compatibility, register/errata equivalence and boot-image compatibility have not been established.

The controller-family capabilities are encouraging: USB Audio Class 1.0, four isochronous DMA channels, multiple codec serial inputs/outputs, 24-bit I2S shift registers, and an 8052 boot-ROM path that loads application code from external EEPROM into 8 KiB RAM are documented for the family. These are controller capabilities, not proof of the standard Mbox board's actual pin wiring or firmware.

### B2. A 4-in/2-out class-compliant implementation has a tight endpoint-buffer budget

The standard Mbox descriptor audit records three audio data endpoints at a maximum packet size of 296 bytes (playback OUT `0x03`, capture IN `0x85`, capture IN `0x86`) plus a 3-byte feedback endpoint. With X/Y double buffering rounded to the TUSB3200's 8-byte allocation units, the current firmware-branch estimate is 1,792 bytes for those endpoints. Adding single-buffered 8-byte EP0 IN and OUT would bring the provisional subtotal to 1,808 bytes out of the documented 1,832-byte endpoint data-buffer pool, leaving only 24 bytes. This remains conditional: the original firmware's actual EP0 allocation mode and any reserved buffers/alignment must be recovered.

This makes 48 kHz the credible initial target. The corresponding 96 kHz three-stream double-buffered arrangement exceeds the documented endpoint data-buffer pool under this model. This is a capacity analysis, not a complete USB schedule or proof of implementation.

### B3. Preserve the hard 24-bit capture requirement

The Mini firmware reports a TUSB3200A capture byte-order problem when BYOR is enabled for 3-byte samples, and uses a 16-bit capture workaround. BYOR is shared with playback, so simply disabling it is not a full-duplex fix. A possible software-compensation route remains speculative and would need to preserve 24-bit data in both directions.

The standard-device Linux quirk independently declares S24_3BE playback on interface 2 and S24_3BE capture on interface 4 at 48 kHz. It ignores interface 5, so it does not establish the full four-input simultaneous topology. The firmware path must retain **genuine 24-bit capture** as a hard acceptance gate; a 16-bit-only result is not acceptable.

The detailed TUSB3200C feasibility and buffer analysis remains on the existing parallel branch:
`research/standard-mbox2-tusb3200c-firmware-feasibility-2026-12-16.md`
in `research/firmware-class-compliant-parallel`. Keep that branch as the secondary research archive; do not merge experimental firmware implementation into the primary user-space branch.

### Updated immediate work order

1. **Primary:** trace the exact Mavericks `FirmwareHandshake(false)` caller and the `CreateAudioEngines()` failure gates, then map them against Linux's 18-byte status/descriptor-refresh/config-reset sequence.
2. **Primary:** determine, from Apple API/source evidence, what is actually permitted for a device-recipient endpoint-zero control request while `usbaudiod` owns the audio interfaces. Do not infer permission from device-level open alone.
3. **Primary:** prepare the corrected read-only Core Audio inventory for the next available M1 Pro session; preserve raw output and checksums.
4. **Secondary:** retain the TUSB3200C/A distinction, 1,832-byte endpoint-buffer budget and mandatory 24-bit capture gate. Do not start firmware coding until controller identity, board routing and recovery are established.
