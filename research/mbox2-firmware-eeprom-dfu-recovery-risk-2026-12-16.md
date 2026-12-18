# Mbox 2 firmware storage and recovery-risk addendum

**Date:** 16 December 2026  
**Scope:** Static review of public documentation and user reports only. No firmware was downloaded, parsed, executed, or written. No hardware operation was performed.

## Why this addendum matters

The earlier firmware feasibility note correctly treated the TUSB3200 EEPROM architecture and the Mbox 2's reported firmware payload size as suggestive, not proven. Newer community reports add much stronger board-level clues: an Mbox 2 firmware EEPROM identified as a 24LC64, a reported successful recovery by programming that EEPROM externally, and mixed results from USB DFU updates. This improves our understanding of the likely storage architecture while strengthening the case for not experimenting with firmware on the user's working unit.

## 1. Evidence for the Mbox 2 EEPROM

A community troubleshooting thread reports that a failed firmware update left one Mbox 2 unusable. The reported recovery involved removing the 8-pin firmware EEPROM at board location U100, identifying it as a 24LC64, programming it externally with the extracted Mac v1.43 `firmware.bin`, and reinstalling it. A later commenter reports the same chip as an AT24C64 and a successful reprogramming. Another comment says a corrupted 1.38 image occupied through offset 0x1ED7, while the 1.43 image occupied through 0x1F08, with unused EEPROM bytes left as 0xFF.

Source: https://gist.github.com/vectorsigma/37c8e9993de29b25caef6c9c2686797b

This is user-reported evidence, not a verified schematic or inspection of the user's exact board. It strongly suggests at least some standard Mbox 2 board revisions use a 64-Kbit (8-KiB) serial EEPROM at U100. The user's PCB revision and component marking remain unverified.

## 2. The TI boot-ROM documentation now has a closer match

The TI TUSB3200 data manual (1999) states that its internal 8052 boot ROM loads application code from an external serial EEPROM over I2C into 8-KiB code RAM. It documents a 12-byte EEPROM header containing a signature, header version, EEPROM type, data type, payload length and checksum. It lists 24C32 and 24C64 EEPROMs and says applications commonly use devices capable of storing up to 8 KiB of program code.

The manual also states that the controller stays disconnected from USB while the code is loaded; after the application starts, it connects and enumerates using identifiers from the stored USB device information.

Primary TI source:
- https://www.keil.com/dd/docs/datashts/ti/tusb3200.pdf
- Relevant sections: 2.2.2 Device Initialization; 2.2.2.1 Boot Load from EEPROM; 2.2.2.2 EEPROM Header; 2.2.2.3 Application Code; Appendix A memory map.

This is a notably close architectural match to the community report of a 24LC64 on the Mbox 2 board. It still does not prove the reported TUSB3200C uses the exact same ROM/header behaviour as the TUSB3200 documented in the 1999 data manual, nor that the Mbox's `firmware.bin` is a byte-for-byte TI EEPROM image. The exact chip suffix, silicon revision, board circuit and image format need independent confirmation.

### Size arithmetic (not a format proof)

- 24LC64 capacity: 64 Kbit = 8,192 bytes.
- Reported v1.43 `firmware.bin`: 7,945 bytes (0x1F09).
- If that file is a raw application payload and a 12-byte TI-style header is additionally required, the combined size would be 7,957 bytes, leaving 235 bytes in an 8-KiB EEPROM.

This numerical fit is interesting but must not be treated as confirmation. The reported firmware binary may itself include a header, use a different format, or be programmed with a different offset/metadata arrangement. We need to inspect an authentic official image and compare it to the actual EEPROM layout before making any claim.

## 3. USB DFU update reports: mixed, not a dependable recovery guarantee

The same public thread contains several distinct experiences:

- One user reports successful v1.43 updates using a Windows XP / Pro Tools installation path.
- Another reports recovering a device only after externally reprogramming the 24LC64 EEPROM, following a failed update.
- A later user reports a Linux `fwupdtool install-blob` method successfully updating four Mbox 2 units.
- Other users report that the same general Linux method failed on 1.38 units: the device reappeared under another product ID but retained bcdDevice 1.38, and the tool reported DFU descriptor/cleanup errors. One contributor suspected a hardware problem and stopped rather than continuing.

These are anecdotal, uncontrolled reports. They show that USB DFU can work in some circumstances, and that failures can occur. They do not establish which updater, kernel, DFU implementation, USB controller, firmware state or board revision is required. They do not prove that an unsuccessful update is always recoverable over USB.

The community thread also contains a report of a failed update that required chip-level EEPROM programming. That is a serious risk signal. It is not a recovery method we should attempt on the user's unit.

## 4. What this means for the user's 1.38 device

The user's reported USB bcdDevice is 1.38.

A community guide suggests 1.38 may already be the minimum revision needed for the Linux Mbox 2 support path, while the original 2021 report explicitly documents a 1.24 device failing to reach Linux's 0x02 ready response and a 1.43 device succeeding. Neither establishes the exact behaviour of every 1.38 device.

A later 2025 thread participant reports a failed attempt to move a 1.38 device to 1.43, with the device still enumerating as 1.38 afterwards. That is not evidence that all 1.38 units fail or that the firmware is corrupt. It reinforces that there is no reason to update a working 1.38 device merely to chase an unproven threshold.

**Current decision:** Do not recommend updating the user's 1.38 firmware for the present macOS driver project. First establish whether 1.38 already behaves as required under the documented Linux status exchange, using existing static evidence or independent reports. The user's immediate driver path is not dependent on flashing firmware.

## 5. Firmware update and recovery decision gates

Before any update is even considered for a separate test unit, all of the following must be satisfied:

1. Obtain authentic official Mac v1.43 package(s) as static files and independently hash the actual `firmware.bin`. Do not rely on the malformed 36-character digest reproduced in one community article.
2. Determine whether the extracted binary is raw application code, a TI-style EEPROM image, or a vendor-specific DFU payload. Verify header, payload length, checksum and address/offset assumptions without writing anything.
3. Identify the exact USB DFU interface, descriptors, transfer sequence, device states and expected re-enumeration from static updater/tool analysis and reliable documentation.
4. Establish what happens if power or USB communication fails during erase/write. Do not assume the TUSB3200 ROM automatically recovers a partially erased external EEPROM.
5. Prove a repeatable restore path using a separate sacrificial/test Mbox 2, ideally with a verified full EEPROM backup and known-good programmer image. Chip removal/desoldering is not an acceptable recovery plan for the user's working unit.
6. Only then consider a user-approved test on separate hardware.

Until these gates are met, firmware work remains research-only.

## 6. Consequence for a future class-compliant firmware project

The EEPROM evidence makes custom firmware technically more plausible: if the board really uses a TUSB3200-family controller with an 8-KiB EEPROM-loaded 8052 application, the USB controller's application behaviour may be firmware-defined. TI's reference documentation describes UAC-capable streaming architecture and DMA/codec interfaces.

But class compliance is not a descriptor-only patch. The custom image would have to preserve the Mbox 2's audio codec wiring, analog inputs/outputs, S/PDIF paths, sample-rate and clock handling, controls, endpoint scheduling and isochronous streaming. It would also need a robust, verified update/recovery mechanism. The available evidence does not yet tell us whether the original application source or a complete hardware programming specification exists.

This remains a promising long-term research direction, not a commitment to replace the current driver work.

## Evidence classification

**Primary TI documentation:** TUSB3200 internal 8052 boot ROM, external EEPROM load, 8-KiB code RAM, documented 24C64 support and EEPROM header format.

**Secondary Mbox 2 reports:** U100 marked 24LC64/AT24C64 on some boards; external EEPROM reprogramming reportedly restored devices; USB DFU updates succeeded for some units and failed for others.

**Unknown:** user's exact U100 marking and board revision; exact TUSB3200C ROM compatibility with the TUSB3200 data manual; exact `firmware.bin` format; whether DFU updates the EEPROM or another storage path; guaranteed rollback/recovery; whether the user's 1.38 needs any update.

**Not authorised:** running an updater, using `fwupdtool` against the user's device, DFU writes, EEPROM programming, chip removal, resets, or any other hardware-changing operation.
