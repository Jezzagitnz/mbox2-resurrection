# Linux Mbox 2 quirk: detailed source cross-check — 15 December 2026

## Source examined

The current upstream Linux kernel source was checked directly in `sound/usb/quirks-table.h`, at the Digidesign Mbox 2 entry:

- Source: https://kernel.googlesource.com/pub/scm/linux/kernel/git/torvalds/linux/+/b09891598557a0ef408d9a7605e72ed3c67c8c15/sound/usb/quirks-table.h
- Relevant source lines in the rendered file: 2908–2990.
- Device match: VID `0x0dba`, PID `0x3000`.

This is a Linux driver's fixed quirk declaration. It is useful corroborating evidence, not a substitute for the original Mavericks binary or a fresh descriptor capture from the target device.

## Explicit Linux quirk mapping

| Interface | Linux quirk | Direction / endpoint | Alt | Format | Channels | Rate |
|---:|---|---|---:|---|---:|---:|
| 0 | Ignore | — | — | — | — | — |
| 1 | Ignore | — | — | — | — | — |
| 2 | Fixed audio endpoint | Playback, OUT `0x03` | 2 | `S24_3BE` | 2 | 48 kHz |
| 3 | Ignore | — | — | — | — | — |
| 4 | Fixed audio endpoint | Capture, IN `0x85` | 2 | `S24_3BE` | 2 | 48 kHz |
| 5 | Ignore | — | — | — | — | — |
| 6 | Midiman MIDI quirk | OUT `0x02`, IN `0x81` | — | MIDI | 1 cable each way | — |

The Linux declaration confirms that its ALSA implementation treats interfaces 2 and 4 as the only audio streaming interfaces, and treats 0, 1, 3 and 5 as ignored. Interface 6 is MIDI. This makes the current Mbox source's attempted audio-open list `[2, 4, 5]` inconsistent with the Linux mapping: interface 5 is ignored there, and interface 3 is also ignored. It does **not** prove what the original proprietary driver does with all four 12-byte stream-table entries; that still requires disassembly.

## Transfer and endpoint attributes

Playback interface 2:
- Endpoint `0x03` OUT.
- `ep_attr = USB_ENDPOINT_SYNC_ASYNC`.
- `attributes = 0x00` in the quirk's audio-format structure.

Capture interface 4:
- Endpoint `0x85` IN.
- `ep_attr = USB_ENDPOINT_SYNC_SYNC`.
- `attributes = UAC_EP_CS_ATTR_SAMPLE_RATE`.

Interpretation: Linux classifies playback as asynchronous and capture as synchronous. The capture format also advertises the UAC endpoint sampling-frequency control attribute in the quirk metadata, while playback's corresponding field is zero. This is a reason to trace the original driver's endpoint frequency SET_CUR/GET_CUR call sites separately by direction; do not infer symmetric endpoint control.

## Important sample-rate discrepancy

The current Linux quirk advertises only 48,000 Hz for both directions:
- `SNDRV_PCM_RATE_48000`
- `rate_min = rate_max = 48000`
- one-entry `rate_table = { 48000 }`

The recorded original Mavericks driver analysis, however, identifies an explicit valid sample-rate table containing both 44,100 and 48,000 Hz. This discrepancy must remain open. Possible explanations include a conservative Linux quirk limitation, a device/firmware mode distinction, or a difference in what each driver exposes. The Linux entry alone cannot invalidate the original driver's 44.1 kHz path, nor prove that the path works on this physical unit.

## What this source does not tell us

The quirk does not specify:
- endpoint maximum packet size or interval;
- exact per-frame packet lengths;
- isochronous request scheduling implementation;
- the physical analogue-vs-S/PDIF capture source selected by the stereo stream;
- the proprietary firmware handshake;
- why the original driver's table has four stream-interface records;
- whether the original driver uses 44.1 kHz successfully.

Those require the raw USB descriptors, original binary disassembly, and eventually safe hardware validation.

## Consequences for Mbox implementation

1. Treat interface 2 / endpoint `0x03` as the leading playback candidate and interface 4 / endpoint `0x85` as the leading capture candidate, with Linux source as corroboration.
2. Do not open interface 5 as an audio interface merely because the current service list includes it.
3. Keep interface 6 MIDI separate from audio streaming and from device-level vendor control.
4. Model playback and capture scheduling separately: asynchronous OUT and synchronous IN according to the Linux quirk.
5. Do not hard-code 48 kHz as the final supported-rate list until original-driver rate paths and device evidence are reconciled.
6. Do not claim that the Linux quirk proves the complete proprietary interface topology.

## Validation status

- Read-only inspection of upstream Linux source.
- No original binary was disassembled in this work.
- No Mbox source implementation changed.
- No USB hardware was accessed.
- No transfer or firmware command was sent.
