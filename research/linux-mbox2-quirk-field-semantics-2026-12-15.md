# Linux Mbox 2 quirk — field-level interpretation addendum

**Date:** 15 December 2026  
**Scope:** Clarifies exactly what the upstream Linux Mbox 2 fixed-endpoint quirk states, and how the Linux helper resolves its alternate-setting and packet fields.  
**Sources:** Linux kernel `sound/usb/quirks-table.h` and `sound/usb/quirks.c`, commit `b09891598557a0ef408d9a7605e72ed3c67c8c15`.

## 1. Exact fixed-endpoint profile

The quirk declares two `QUIRK_AUDIO_FIXED_ENDPOINT` records:

| Field | Playback | Capture |
|---|---|---|
| `ifnum` | 2 | 4 |
| `iface` | 2 | 4 |
| `altsetting` | 2 | 2 |
| `altset_idx` | 1 | 1 |
| `ep_idx` | default 0 | default 0 |
| PCM format | `S24_3BE` | `S24_3BE` |
| Channels | 2 | 2 |
| Endpoint address | `0x03` OUT | `0x85` IN |
| `attributes` | `0x00` | `UAC_EP_CS_ATTR_SAMPLE_RATE` |
| `ep_attr` | `USB_ENDPOINT_SYNC_ASYNC` | `USB_ENDPOINT_SYNC_SYNC` |
| Rates | fixed 48,000 Hz | fixed 48,000 Hz |

The composite quirk explicitly marks interfaces 0, 1, 3 and 5 ignored. Interface 6 is separately declared as a one-cable Midiman MIDI interface with OUT endpoint `0x02`, IN endpoint `0x81`, and IN interval `0x01`.

## 2. Confirmed meaning of altsetting vs altset_idx

The distinction is now confirmed from `create_fixed_stream_quirk()` in `sound/usb/quirks.c`:

- `altset_idx` is used as an index into `iface->altsetting[]`.
- The helper selects `iface->altsetting[fp->altset_idx]`, here array index 1.
- It then reads that selected descriptor's `bAlternateSetting`; the table's `altsetting = 2` is the actual USB alternate-setting value.
- It validates that the descriptor has the endpoint selected by `ep_idx` (default zero for these records).

Therefore the Linux quirk is specifically selecting the **second alternate-setting descriptor in the interface's descriptor array**, whose USB alternate-setting value is expected to be **2**. This is not a guess based on the names; it follows directly from the helper's array lookup and descriptor use.

## 3. Packet geometry is descriptor-derived by Linux

The Mbox table does not hard-code `maxpacksize` or `datainterval`. However, this does **not** mean Linux lacks those values:

- If `datainterval` is zero, `create_fixed_stream_quirk()` derives it using `snd_usb_parse_datainterval()` on the selected alternate descriptor.
- If `maxpacksize` is zero, it reads `wMaxPacketSize` from the selected endpoint descriptor, using `ep_idx`.
- For these Mbox entries, `ep_idx` is zero by static zero-initialisation, so the first endpoint in the selected alternate descriptor is used.
- The endpoint address/direction declared in the quirk (OUT `0x03` or IN `0x85`) must correspond to that selected endpoint; this is a consistency check to perform against the actual descriptor capture.

This gives a more precise conclusion: the Linux quirk does not publish packet size or interval constants, but the Linux helper obtains them from the actual USB descriptors. Mbox code should do the same rather than inventing constants or deriving packet sizes from sample rate alone.

## 4. Endpoint attribute interpretation

In this quirk's `audioformat` structure, `ep_attr` supplies the endpoint synchronisation type. The values distinguish asynchronous playback from synchronous capture. They should not be copied into a raw USB endpoint descriptor as though they were the complete `bmAttributes` byte.

The records are `QUIRK_AUDIO_FIXED_ENDPOINT` audio records, i.e. fixed isochronous audio streams. The quirk's `ep_attr` field alone does not provide every raw endpoint attribute bit.

## 5. Format declaration

`SNDRV_PCM_FMTBIT_S24_3BE` means signed 24-bit PCM in three-byte big-endian samples as presented to ALSA. It is strong evidence for the Linux driver's chosen PCM representation, but is not by itself a byte-for-byte capture of the proprietary macOS driver's wire handling. The Mbox conversion layer should remain parameterised until the original binary or captured audio confirms the wire representation.

## 6. Linux setup side effect and asymmetric sample-rate control

After creating the fixed stream record, the helper calls `usb_set_interface(chip->dev, fp->iface, 0)`, then initialises pitch and sample rate (using the quirk's `rate_max`, 48 kHz here). This is Linux ALSA's own setup sequence. It is useful evidence of what that driver does, but it is not proof that the original Mavericks driver uses the same order or that this sequence is safe to replay through the macOS implementation.

The subsequent UAC1 sample-rate helper in `sound/usb/clock.c` adds an important directional distinction:

- It returns immediately when `fmt->attributes` does not contain `UAC_EP_CS_ATTR_SAMPLE_RATE`. Therefore the Mbox playback record (`attributes = 0`) does not receive this endpoint sample-rate request through this helper.
- The capture record does contain that bit. For capture, Linux sends a class-specific endpoint `SET_CUR` request with a three-byte little-endian sample-rate value, `wValue = UAC_EP_CS_ATTR_SAMPLE_RATE << 8`, and `wIndex = fmt->endpoint` (the endpoint address, `0x85`).
- Unless a quirk suppresses readback, Linux then sends `GET_CUR` to the same endpoint and compares the returned three-byte value with the requested rate. A failed GET is treated as a non-fatal readback limitation after the SET succeeds.

This is a standard UAC endpoint sampling-frequency control path, not the separate proprietary `C0/85` firmware handshake. It also does not explain or replace the previously recorded Linux device-start/firmware transactions involving indices `0x0085`, `0x0086` and `0x0003`; those must remain a separate protocol stage until their own call sites are traced.

## 7. Separate Linux proprietary boot/initialisation sequence

The Mbox-specific code in `snd_usb_mbox2_boot_quirk()` performs a distinct startup path:

1. It checks the active configuration descriptor's total length is 646 bytes.
2. It polls a vendor control transaction with request `0x85`, request type `0xC0`, value `0x0001`, index `0x0000`, and an 18-byte response buffer. It waits 500 ms between polls, up to ten iterations, until response byte zero is `0x02`; `0x01` denotes loading.
3. It rereads the device descriptor and calls `usb_reset_configuration()`.
4. It invokes `mbox2_setup_48_24_magic()`, which contains four further raw control calls. The first uses request/type `0x01/0x22`, value `0x0100`, index `0x0085`, length 3; the next three use request/type `0x81/0xA2`, value `0x0100`, indices `0x0085`, `0x0086`, and `0x0003`, each length 3. The three-byte sample-rate payload is `80 BB 00` (48 kHz).

This is separate from the UAC endpoint-rate helper above. In particular, do not mislabel the three `0x0085/0x0086/0x0003` transactions as three ordinary endpoint sample-rate writes. They are in a separate Mbox-specific magic initialisation routine. The Linux code is the source for these exact argument tuples; their electrical/protocol meaning should not be inferred from the numeric fields alone.

The boot routine also rereads descriptors and resets the USB configuration. That Linux behaviour is evidence about Linux's startup implementation only. It is not permission or a recommendation to reproduce a reset/reconfiguration sequence in the Mbox macOS project, whose agreed initial design excludes automatic reset/re-enumeration and requires explicit review before any hardware-changing request.

## 8. Implementation implications

1. Keep the Linux candidate topology limited to interface 2 playback and interface 4 capture; do not open 3 or 5 merely because the original driver's private table contains records for them.
2. Treat playback and capture as distinct synchronisation modes.
3. Read the selected alternate-setting and endpoint descriptors to obtain actual packet size and service interval.
4. Preserve both descriptor-array index and USB alternate-setting value as separate fields.
5. Keep interface 6 MIDI separate from the two audio streams.
6. Keep the original-driver evidence authoritative for reconstructing the macOS driver's behaviour; Linux remains corroboration, not a replacement.

## 9. Verification status

- Exact Mbox quirk values were read from upstream `quirks-table.h`.
- The `altset_idx`, endpoint-index, descriptor-derived interval/packet-size behaviour, and Linux setup order were traced in `create_fixed_stream_quirk()` in `quirks.c`.
- The asymmetric playback/capture sample-rate control path was traced in `set_sample_rate_v1()` in `clock.c`; only capture carries the endpoint sample-rate-control attribute in the Mbox quirk.
- The separate boot poll and four-call magic sequence were traced in `snd_usb_mbox2_boot_quirk()` and `mbox2_setup_48_24_magic()` in `quirks.c`.
- This source analysis does not validate the proprietary Mavericks implementation.
- No Mbox hardware was accessed and no USB request was sent.
- No Mbox implementation code was changed by this note.
