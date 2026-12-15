# Linux Mbox 2 quirk — field-level interpretation addendum

**Date:** 15 December 2026  
**Scope:** Clarifies exactly what the upstream Linux Mbox 2 fixed-endpoint quirk states, and what it does not state.  
**Source:** Linux kernel `sound/usb/quirks-table.h`, commit `b09891598557a0ef408d9a7605e72ed3c67c8c15`, Mbox 2 entry around lines 2908–2990.

## 1. Exact fixed-endpoint profile

The quirk declares two `QUIRK_AUDIO_FIXED_ENDPOINT` records:

| Field | Playback | Capture |
|---|---|---|
| `ifnum` | 2 | 4 |
| `iface` | 2 | 4 |
| `altsetting` | 2 | 2 |
| `altset_idx` | 1 | 1 |
| PCM format | `S24_3BE` | `S24_3BE` |
| Channels | 2 | 2 |
| Endpoint address | `0x03` OUT | `0x85` IN |
| `attributes` | `0x00` | `UAC_EP_CS_ATTR_SAMPLE_RATE` |
| `ep_attr` | `USB_ENDPOINT_SYNC_ASYNC` | `USB_ENDPOINT_SYNC_SYNC` |
| Rates | fixed 48,000 Hz | fixed 48,000 Hz |

The composite quirk explicitly marks interfaces 0, 1, 3 and 5 ignored. Interface 6 is separately declared as a one-cable Midiman MIDI interface with OUT endpoint `0x02`, IN endpoint `0x81`, and IN interval `0x01`.

## 2. Important interpretation boundaries

### 2.1 `ep_attr` is not the complete raw endpoint descriptor

In this quirk's `audioformat` structure, `ep_attr` is used to describe the endpoint synchronisation type. The values above distinguish asynchronous playback from synchronous capture. They should not be copied into a raw USB endpoint descriptor as though they were the complete `bmAttributes` byte.

The records are `QUIRK_AUDIO_FIXED_ENDPOINT` audio records, i.e. fixed isochronous audio streams. The quirk's `ep_attr` field alone does not provide every raw endpoint attribute bit or the endpoint's maximum packet size.

### 2.2 No Mbox maximum packet size is declared here

Unlike some other fixed-endpoint entries in the same Linux table, the Mbox 2 records do not set `maxpacksize` or `datainterval`. Do not derive a packet size from this quirk, and do not mistake the absence of those initialisers for a zero-byte endpoint. Obtain the actual endpoint descriptor values from the device's configuration descriptor.

### 2.3 `altsetting` and `altset_idx` are distinct fields

The quirk explicitly supplies both `altsetting = 2` and `altset_idx = 1`. Preserve both observations in the evidence ledger. Do not collapse them into one number or assume the second is a USB alternate-setting number. Confirm their operational use in the Linux fixed-endpoint setup path before using either as a descriptor-array index in Mbox code.

### 2.4 Format declaration

`SNDRV_PCM_FMTBIT_S24_3BE` means signed 24-bit PCM in three-byte big-endian samples as presented to ALSA. It is strong evidence for the Linux driver's chosen PCM representation, but is not by itself a byte-for-byte capture of the proprietary macOS driver's wire handling. The Mbox conversion layer should remain parameterised until the original binary or captured audio confirms the wire representation.

## 3. Implementation implications

1. Keep the Linux candidate topology limited to interface 2 playback and interface 4 capture; do not open 3 or 5 merely because the original driver's private table contains records for them.
2. Treat playback and capture as distinct synchronisation modes.
3. Do not calculate isochronous packet geometry from this quirk. Use the actual endpoint descriptors plus verified format/rate.
4. Preserve the distinction between alternate-setting value and Linux's `altset_idx`.
5. Keep interface 6 MIDI separate from the two audio streams.
6. Keep the original-driver evidence authoritative for reconstructing the macOS driver's behaviour; Linux remains corroboration, not a replacement.

## 4. Verification status

- The exact field values above were read from the upstream Linux kernel source at the cited commit.
- The Linux helper/setup code has not yet been traced far enough to explain the operational semantics of `altset_idx`; that is explicitly left open.
- No Mbox hardware was accessed and no USB request was sent.
- No Mbox implementation code was changed by this note.
