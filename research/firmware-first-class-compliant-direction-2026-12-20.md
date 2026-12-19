# Firmware-first route: class-compliant Mbox 2

Date: 2026-12-20

## Decision

The USB host-to-gadget bridge is rejected as a project fallback. It is not portable in the intended sense and defeats the requirement that the Mbox 2 plug directly into a laptop.

The preferred fallback is now firmware-first:

- preserve the original portable USB interface and hardware;
- determine whether stock firmware 1.43 fixes the device's readiness/initialisation behaviour on modern macOS;
- if not, investigate whether firmware can be modified so the existing USB audio interfaces enumerate and operate as a robust USB Audio Class device;
- retain only a small host preference/control utility if the firmware can expose standard UAC controls.

This is a research direction, not a claim that a replacement firmware image or safe flashing path has been developed.

## 1. New public evidence: stock firmware 1.43

A public GitHub gist documents the Mbox 2 firmware update history and links the official Intel Mac updater DMG. A 2025 comment reports extracting:

`Mbox 2 Firmware Updater1.43_INTEL.app/Contents/MacOS/firmware.bin`

and flashing four Mbox 2 units using fwupd. Another user reports a successful update from an older revision and confirms USB revision 1.43 after reconnecting.

Source: https://gist.github.com/vectorsigma/37c8e9993de29b25caef6c9c2686797b (comments around lines 190–241).

The same thread shows important failure modes:
- some fwupd versions report truncated DFU descriptors / no firmware chunks;
- some devices remain at 1.38 after attempted update;
- a user reports that fwupd 1.8.12 bricked a device;
- a later comment reports success using Ubuntu 24.04 on older hardware.

Therefore the updater is not a safe generic command to run blindly. No flashing is authorised or proposed in this note.

## 2. What firmware 1.43 does not yet prove

The reports establish that a 1.43 image exists and can be written to at least some devices. They do not establish that 1.43:
- changes the USB Audio Class descriptors;
- makes the device fully class-compliant on macOS;
- exposes four capture channels to a generic host;
- removes the vendor-specific readiness handshake;
- fixes the current Mbox 2 zero-stream / transient-publication behaviour.

The Linux quirk and MboxDIY continue to describe a two-channel capture path on interface 4 and two-channel playback on interface 2. A successful 1.43 update followed by Linux audio operation is not evidence of four-input support or macOS stream publication.

## 3. First firmware investigation: compare before writing

Before any hardware update, obtain and preserve:
1. the exact official 1.43 DMG and its extracted `firmware.bin`;
2. cryptographic hashes and file sizes;
3. the currently preserved original USB configuration descriptor (646 bytes);
4. the exact current device `bcdDevice` and descriptor set from the user's unit, using read-only collection;
5. any available older firmware image or firmware dump from a known revision.

Then statically inspect:
- image container/header and target hardware/revision checks;
- MCU/processor family and memory layout, if identifiable;
- bootloader versus application firmware boundaries;
- strings, USB request handlers and endpoint/interface initialisation;
- audio codec/DSP initialisation and clock setup;
- whether USB descriptors are stored in firmware or fixed in a USB controller/EEPROM;
- whether the 1.43 image contains a complete application or only a patch/update payload.

The existing USB descriptor file is a useful baseline. If descriptors are fixed in a USB controller or external EEPROM rather than the firmware image, rewriting the application may not change the class topology at all.

## 4. Two distinct firmware goals

### Goal A: stock firmware 1.43 as a compatibility fix

This is the lowest-risk firmware hypothesis to investigate, but not necessarily low-risk to flash. The first question is whether the user's device is already at 1.38 and whether 1.43 changes startup readiness, stream descriptors or control behaviour.

A controlled comparison should be read-only first:
- compare 1.38 and 1.43 USB descriptors from trustworthy captures;
- compare vendor control request behaviour and response states;
- compare whether macOS's USB service and CoreAudio publication lifecycle differs;
- verify all four physical capture channels independently on a host with a known-good driver.

Only after those comparisons should a firmware update be considered, with a verified image, a device-specific update target, recovery plan and explicit user approval.

### Goal B: custom class-compliant firmware

If the firmware is modifiable and controls USB enumeration, a replacement could present a conventional UAC1 or UAC2 device directly to macOS.

Required functionality:
- two-channel playback and four-channel capture;
- packed 24-bit PCM support (or a standard format the hardware can genuinely produce);
- correct asynchronous playback feedback or a valid clock topology;
- correct capture synchronisation across interfaces/channels;
- standard sample-rate and clock-source controls;
- stable descriptors, endpoint packet sizes and alternate settings;
- robust startup with no vendor-specific host handshake required for ordinary audio;
- preservation of hardware-specific controls through standard UAC feature/clock controls where possible.

The current descriptor set already contains UAC1 AudioControl/AudioStreaming interfaces and 24-bit Type I PCM descriptors. That means we may not need a wholly new USB identity or class architecture. The more modest target may be to make the existing class topology truthful and consistently ready before the host enumerates audio streams.

However, firmware source, processor identification, update-image format and recovery/reflash method remain unknown. Replacing firmware is therefore a substantial reverse-engineering task, not a quick preference-utility feature.

## 5. Critical architecture question: where are descriptors generated?

This is the first decisive technical question.

- If the Mbox USB descriptors are held in firmware, a modified firmware may change interface count, Terminal Links, clock entities, endpoint sync types, alternate settings and channel formats.
- If they are held in a dedicated USB interface controller/EEPROM, the main firmware may only initialise the audio DSP and codec. Then class-compliance changes may require a separate EEPROM update or be impossible without board-level programming.
- If the descriptors are already correct but the device requires the proprietary readiness handshake before the audio engine becomes operational, a much smaller firmware change could solve the macOS problem without changing descriptors at all.

The 646-byte descriptor capture and existing firmware image should be analysed together to answer this.

## 6. Required four-channel investigation

The firmware project must not inherit the Linux/MboxDIY two-input limitation.

Original Digidesign driver evidence creates capture engines for interfaces 4 and 5, endpoints 0x85 and 0x86. The Linux quirk and MboxDIY only use interface 4. Before designing firmware changes, recover the original interface 4/5 mapping, clock relationship, sample ordering and synchronisation. The firmware must preserve the original 4-in/2-out capability.

## 7. Project direction

Priority order:
1. Acquire and statically inspect the stock 1.43 firmware image; do not flash.
2. Compare its USB descriptor and startup behaviour against the preserved 1.38-era evidence.
3. Identify the USB controller/MCU and determine where descriptors and boot logic live.
4. Trace the original four-channel capture implementation across interfaces 4 and 5.
5. Decide whether the actual fix is a firmware readiness correction, descriptor/clock correction, or a larger replacement firmware.
6. Only then plan a safe, recoverable firmware update workflow.

No USB bridge is part of the preferred project plan. No firmware write, reset, or other state-changing hardware operation is authorised by this research note.
