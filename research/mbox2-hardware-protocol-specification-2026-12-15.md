# Mbox 2 Hardware and Protocol Specification

**Status:** Working research specification — not yet an implementation contract  
**Updated:** 2026-12-15  
**Target:** Standard Digidesign Mbox 2 (not Mini, Micro or Academic)  
**USB identity:** VID `0x0dba`, PID `0x3000`, device revision `0x0138`

This document consolidates project observations, original-driver reverse engineering and independent Linux kernel evidence. Each claim is labelled by confidence; conflicting evidence remains visible rather than being silently reconciled.

## 1. Device facts

| Property | Current finding | Status |
|---|---|---|
| Device | Standard Digidesign Mbox 2 | Confirmed project hardware |
| VID/PID | `0x0dba:0x3000` | Confirmed |
| Revision | `0x0138` (312) | Confirmed |
| USB speed | Full-speed, 12 Mbps | Confirmed |
| USB configuration | 1 observed | Confirmed observation |
| Physical I/O capability | 4 capture channels: 2 analogue channels plus 2-channel S/PDIF over one coaxial RCA connector / 2 outputs | User-confirmed hardware topology; simultaneous USB exposure still to verify |
| Digital inputs | Two S/PDIF capture channels share one coaxial RCA connector; the two analogue inputs each support Mic XLR, TS instrument and TRS line input formats | Confirmed project hardware knowledge |
| S/PDIF output | Mirrors analogue outputs | Confirmed project hardware knowledge |
| Audio sample rates | 48 kHz in Linux quirk; 44.1/48 kHz in original-driver analysis | Conflict / reconcile |
| PCM representation | Packed 24-bit stereo per direction in Linux quirk | Strong independent evidence; byte order requires confirmation |

## 2. Working USB interface map

The Linux kernel contains a device-specific quirk for VID/PID `0x0dba:0x3000`. Its Mbox 2 mapping identifies interfaces 2 and 4 as audio and interface 6 as MIDI. It ignores interfaces 0, 1, 3 and 5 for this quirk.

| Interface | Working interpretation | Endpoint / alternate setting | Confidence |
|---|---|---|---|
| 0 | Not used by Linux Mbox 2 audio quirk | — | Strong for Linux driver only |
| 1 | Not used by Linux Mbox 2 audio quirk | — | Strong for Linux driver only |
| 2 | Playback | OUT endpoint `0x03`, alternate setting 2 | Strong independent evidence |
| 3 | Not used by Linux Mbox 2 audio quirk | — | Strong for Linux driver only |
| 4 | Capture | IN endpoint `0x85`, alternate setting 2 | Strong independent evidence |
| 5 | Not used by Linux Mbox 2 audio quirk | — | Strong for Linux driver only |
| 6 | USB-MIDI | OUT `0x02`, IN `0x81` | Strong; consistent with project descriptor observation |

The Linux quirk describes **two channels per direction** (stereo), packed 24-bit, 48 kHz streams. It labels playback asynchronous and capture synchronous. The hardware itself has four capture channels: two analogue inputs (each accepting Mic XLR, TS instrument or TRS line) and a two-channel S/PDIF input carried over one coaxial RCA connector. The Linux stereo capture stream therefore does not, by itself, explain how all four hardware capture channels are exposed. The likely question is whether analogue and S/PDIF are selectable capture sources, but that must be established from the original driver and routing controls rather than assumed. See the [Linux USB audio quirk table](https://github.com/torvalds/linux/blob/master/sound/usb/quirks-table.h) and [USB audio quirk implementation](https://github.com/torvalds/linux/blob/master/sound/usb/quirks.c).

**Implementation consequence:** the new audio engine should be designed around interfaces 2 and 4, not the earlier experimental `[2,4,5]` list or topology assigning audio to interfaces 2/3 and 4/5. Interface 6 should be treated as MIDI and kept separate from the audio engine unless later evidence demonstrates a distinct requirement.

This Linux mapping is independent evidence, not proof that every macOS/original-driver capability is identical. Reconcile it against the project's captured descriptors and Mavericks-driver analysis before freezing code.

## 3. Endpoint format and packet details

| Property | Current finding | Status |
|---|---|---|
| Playback endpoint | `0x03` OUT | Strong independent evidence |
| Capture endpoint | `0x85` IN | Strong independent evidence |
| Audio alternate setting | 2 | Strong independent evidence |
| Hardware capture capability | 4 channels: 2 analogue + 2 S/PDIF | User-confirmed; USB transport/routing still to verify |
| Sample width | 24-bit | Strong independent evidence |
| Linux PCM format | `S24_3BE` | Linux driver declaration |
| Actual wire byte order | Not yet confirmed against project captures/original driver | Open |
| Playback synchronisation | Asynchronous in Linux quirk | Strong independent evidence |
| Capture synchronisation | Synchronous in Linux quirk | Strong independent evidence |

Do not assume little-endian packed 24-bit samples merely because that is convenient for the host CPU. Confirm the actual wire representation before implementing conversion.

## 4. Firmware initialisation evidence

### 4.1 Linux implementation

The Linux kernel's Mbox 2-specific code documents the following broad sequence:

1. Check the configuration descriptor length (646 bytes).
2. Issue a vendor control request using request type `0xC0`, request `0x85`.
3. Poll boot status.
4. Read the device descriptor again after boot.
5. Reconfigure the USB device.
6. Perform sample-rate setup, with the quirk configuring 48 kHz.

The Linux code's boot-status transaction is not identical to the transaction recovered from the original Mavericks driver. The Linux implementation uses an 18-byte response and distinguishes boot-loading value `0x01` and boot-ready value `0x02`. Its sample-rate setup prepares the three-byte 48 kHz value `80 BB 00` and sends three class/interface control transfers involving indices `0x0085`, `0x0086` and `0x0003`.

See [Linux quirks.c](https://github.com/torvalds/linux/blob/master/sound/usb/quirks.c).

### 4.2 Original Mavericks driver analysis

Project static analysis of the original Digidesign driver identified:

- A control request `C0/85`.
- `wValue` derived from a Boolean plus one.
- `wIndex=1`.
- A one-byte response.
- Expected response byte `1`.
- Retry intervals of approximately 300 ms, with around 30 attempts.
- An initialisation path involving configuration 1, interface rematching, firmware handshake and audio-engine creation.

The original-driver findings are recorded in the project's research notes, particularly [original-driver audio engine analysis](original-driver-audio-engine-analysis-2026-12-11.md) and [firmware handshake research](firmware-handshake.md).

### 4.3 Unresolved discrepancy

The Linux and Mavericks evidence differs in control-transfer index, response length, expected status values and retry behaviour. These may represent separate stages or different abstractions. Do not merge them into one assumed transaction.

Before implementation, reconstruct the exact stage-by-stage state machine and map each transaction to its original call site.

**Safety rule:** research descriptions are not authorisation to send transfers. Do not automatically issue vendor requests, reset configuration, or change device state until the proposed sequence has been reviewed and explicitly approved.

## 5. USB scheduling

The Mbox 2 is full-speed USB. Its isochronous scheduling must be based on full-speed 1 ms frames and the actual endpoint descriptors.

Matt Housley's Eleven Rack implementation uses high-speed microframe timing. Its 125 μs scheduling assumptions and microframe arithmetic must not be copied into the Mbox engine.

The Mbox implementation must derive:
- service interval and packet geometry from Mbox descriptors;
- full-speed request scheduling;
- asynchronous playback handling;
- synchronous capture handling;
- in-flight transfer depth and re-arming behaviour;
- correct error, underrun and overrun handling.

Do not infer packet sizes from sample rate alone.

## 6. macOS ownership and feasibility gate

Modern macOS observations in this project showed interfaces 1–5 associated with Apple's `usbaudiod`, while interface 6 was observed without an exclusive owner. These observations do not prove that ordinary user-space access to audio interfaces 2 and 4 will succeed.

**Critical gate:** establish whether the engine can obtain the required audio-interface access using ordinary USB open calls while retaining normal macOS security and without disrupting Apple's ownership.

If ordinary access is denied, stop and reassess. No seize fallback, forced capture, SIP changes, Reduced Security, kernel extension or DriverKit detour is permitted by the project architecture.

## 7. Confidence and open questions

| Question | Current answer | Next evidence needed |
|---|---|---|
| Audio interfaces | 2 playback, 4 capture | Compare full descriptor captures and original driver |
| Capture hardware and USB exposure | Hardware has 2 analogue + 2 S/PDIF channels; Linux quirk exposes 2 capture channels | Establish whether the USB stereo stream selects analogue or S/PDIF, or whether another mode exists |
| MIDI interface | 6 | Confirm endpoint/alternate descriptors against existing capture |
| Audio alternate setting | 2 | Confirm all relevant descriptor fields |
| Wire sample byte order | Linux declares S24_3BE | Verify with original driver or captured traffic |
| 48 kHz | Linux quirk supports it | Reconcile exact setup transactions |
| 44.1 kHz | Original-driver analysis indicates support | Identify original rate-selection path and descriptors |
| Firmware handshake | Linux and Mavericks transactions differ | Reconstruct separate stages |
| Ordinary macOS interface access | Not established | Safe ordinary-open feasibility check |
| Full-speed packet geometry | Not fully consolidated here | Descriptor-level endpoint analysis |

## 8. Project constraints

- SIP and normal Startup Security / Full Security remain enabled.
- Use ordinary USB device/interface opens only.
- Never use `USBDeviceOpenSeize` or `USBInterfaceOpenSeize`, including as fallback.
- Do not force ownership away from `usbaudiod`.
- DriverKit remains parked unless the project owner explicitly reopens it.
- No device reset/re-enumeration in the initial implementation.
- No hardware-changing transfer without explicit review and approval.
- Keep this project separate from RAVUNA.


## 9. Linux quirk field-level findings (15 December 2026)

A separate source trace now resolves several details that were previously ambiguous in the Linux cross-check:

- Linux sets `altset_idx = 1` and `altsetting = 2`. In `create_fixed_stream_quirk()`, the former indexes `iface->altsetting[]`; the selected descriptor's `bAlternateSetting` is the latter. Thus Linux selects descriptor-array entry 1, whose actual alternate-setting value is 2.
- The Linux quirk leaves `maxpacksize` and `datainterval` unset, but the helper fills them from the selected endpoint descriptor. The first endpoint is used (`ep_idx` defaults to zero). Our implementation should derive packet geometry from the real descriptor, not invent constants.
- The Mbox playback quirk has no endpoint sample-rate-control attribute. The capture quirk does. Linux's UAC1 helper therefore skips endpoint rate SET/GET for playback but sends a standard class-specific endpoint sample-rate SET_CUR (and normally GET_CUR readback) for capture, using endpoint `0x85`.
- This standard UAC capture-rate request is separate from the Mbox-specific firmware/startup sequence.

The Linux Mbox-specific startup routine separately checks the 646-byte configuration descriptor, polls vendor request `0x85` / type `0xC0` with value `0x0001`, index `0x0000`, and an 18-byte response, then rereads the device descriptor, resets configuration and runs a four-call 48 kHz initialisation routine. The three final 3-byte writes use indices `0x0085`, `0x0086` and `0x0003`; these must not be confused with the single capture endpoint UAC sample-rate SET_CUR/GET_CUR path.

These are Linux implementation facts only. They do not supersede the differing Mavericks-driver handshake evidence, do not authorise replaying Linux control transfers, and do not change the Mbox project's no-automatic-reset/no-seize constraints. See [Linux quirk field-semantics addendum](linux-mbox2-quirk-field-semantics-2026-12-15.md) for source-level details.
