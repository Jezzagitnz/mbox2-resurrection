# Mbox 2 Mini open-firmware source audit — 16 December 2026

**Scope:** static source review only. No hardware access, EEPROM access, firmware build, or flashing performed.
**Reference project:** https://github.com/ItsMeATaco/mbox2-mini-open-firmware
**Reference revision inspected:** main tree SHA `73a0d66e646c79b3ff3a406618f5b32c05aebe04`.

## Executive finding

The Mini project is substantially more useful than a simple proof that a related device can enumerate as USB Audio Class 1.0. Its source documents a complete TI TUSB3200A firmware architecture: USB Audio Class descriptors, DMA-to-codec routing, clock generation and host-synchronised rate control, converter reset sequencing, EEPROM image construction, read-back verification and a vendor maintenance interface.

There is also an important hardware overlap: the Mini firmware's audio source explicitly names a CS4392 DAC and CS5361 ADC — the same converter pair reported for the standard Mbox 2 in the separate 2021 repair report. This increases the value of the source as an audio-path reference. It does **not** prove identical board wiring, controller silicon, clock/reset polarity, pin assignments, or digital S/PDIF topology.

## Findings from source

### USB Audio Class topology

`firmware/src/descriptors.c` defines:
- USB Audio Class 1.0 control interface;
- separate stereo playback and stereo capture streaming interfaces;
- 24-bit stereo playback at 44.1/48 kHz;
- 16-bit stereo capture at 44.1/48 kHz;
- alternate setting 0 with no isochronous bandwidth, alternate setting 1 for active streaming;
- a separate vendor-specific maintenance interface.

The descriptors explicitly describe only stereo playback/capture. They are not a template for the standard Mbox 2's four logical input channels. The standard device's S/PDIF capture path would need to be mapped and budgeted separately.

### Codec and clock path

`firmware/src/audio.c` documents the Mini project's tested configuration:
- CS4392 DAC and CS5361 ADC;
- TUSB3200A I2S codec port;
- the TUSB3200A generates LRCK/SCLK and master clock;
- 24-bit playback;
- capture restricted to the top 16 bits because the author reports a TUSB3200A DMA/byte-order limitation for 3- and 4-byte capture samples;
- a USB-frame-synchronised clock loop adjusts the TUSB3200A synthesiser to keep the audio clock aligned to USB;
- converter reset timing is important: the DAC is held reset until supplies and clocks settle.

The source comments record hardware measurements and failed configurations. This is valuable engineering evidence, but those measurements are for the Mini board and must not be assumed to describe the standard Mbox 2's wiring.

### Shared-clock constraint

`firmware/src/main.c` makes both streaming interfaces share one master clock. A sample-rate request for one direction is rejected if the other direction is already streaming at a different rate. This is a deliberate and sensible constraint for a device with one clock domain. A standard Mbox 2 implementation must account for the same issue if its converters and S/PDIF transceiver share clocking.

### EEPROM image format

`firmware/mkimage.py` constructs a TUSB3200-family EEPROM image:
- 12-byte header;
- TI signature `0x04513200`;
- EEPROM type `0x0A` (24C64);
- application-code payload type `0x01`;
- payload size and 16-bit additive checksum;
- firmware payload loaded at address zero into the controller's 8 KiB program RAM.

This format matches the TI TUSB3200A manual's documented header. It is **not yet independently proven** to be the exact format/version convention used by every standard Mbox 2 board or its factory firmware.

### Backup, verification and recovery approach

The Mini project's Raspberry Pi tools implement:
- read-only EEPROM backup;
- repeated full-chip reads with per-byte majority voting;
- validation of signature, size and checksum;
- backup saved before writes;
- page writes followed by whole-chip read-back and repair attempts;
- a documented restore operation using the saved original image.

The README explicitly says first installation requires direct EEPROM access because the stock Avid firmware does not accept the project's update protocol. Subsequent updates are sent over USB after the replacement firmware has installed its vendor maintenance interface.

This is a useful model for a future recovery design, not permission to use the Mini wiring or scripts on the standard unit. The README also documents physical soldering to the Mini's EEPROM and cautions against adjacent 3.3 V. We will not translate those instructions to the standard board without exact board identification and a separately reviewed electrical plan.

## Relevance to the standard Mbox 2

| Question | New evidence | Remaining uncertainty |
|---|---|---|
| Can a related Mbox 2-family controller run UAC1? | Yes; complete public Mini implementation | Standard controller variant and descriptors |
| Are audio converters potentially shared? | Mini source names CS4392 + CS5361, matching parts reported for standard Mbox 2 | Confirm exact standard board revision and signal wiring |
| Can TI controller firmware drive converters directly? | Mini source shows I2S + DMA + synthesised clocks | TUSB3200C compatibility and standard board routing |
| Can EEPROM be backed up and restored in principle? | Mini project has robust read/verify/restore tooling | Standard board EEPROM identity, WP state, access and recovery |
| Does the Mini design expose all standard Mbox channels? | No; its descriptors expose stereo in/out only | Need a separate 4-in/2-out plus S/PDIF design and packet budget |

## Updated feasibility assessment

The firmware route is more credible than before, because the Mini source and standard-device repair report point toward a related TI USB streaming-controller architecture and the same reported ADC/DAC models. However, the critical uncertainty is now narrower and more concrete:

1. Is the standard unit's reported TUSB3200C sufficiently compatible with the TUSB3200A programming model, boot ROM, memory map, codec port, DMA and USB blocks?
2. Does the standard board connect the CS5361/CS4392 to equivalent TUSB3200 codec-port pins, or are there different routing/clock/reset details?
3. How is the CS8427 S/PDIF transceiver connected and clocked, and can its stereo input be exposed alongside analog capture within full-speed USB bandwidth and endpoint/DMA limits?
4. Does the standard unit's EEPROM contain the same TI header format and have a non-destructive, repeatable read-back path?
5. Can a recovery method be established that does not depend on an unverified bootloader entry or risky board rework?

A particularly important distinction: the Mini firmware's 16-bit capture is a limitation of its tested TUSB3200A implementation, not evidence that the standard Mbox 2's CS5361 ADC is only 16-bit. The standard firmware design must not silently inherit that quality compromise without a deliberate decision.

## Next static work

1. Compare TI TUSB3200A and TUSB3200/TUSB3200C documentation and establish what is actually documented for the C suffix. Do not infer equivalence from the family name.
2. Obtain more standard Mbox 2 board photos/repair evidence to validate controller, EEPROM, codec and S/PDIF pin routing.
3. Inspect the official standard Mbox 2 updater packages and reported 1.38/1.43 payloads statically; independently verify hashes and image layout.
4. Derive a standard-device stream plan: analog stereo capture + S/PDIF stereo capture + analog stereo playback (with S/PDIF output mirroring analog output), 44.1/48 kHz, and explicit packet/DMA/clock requirements.
5. Keep the original user-space driver path moving independently.

## Safety boundary

No Mini firmware binary, pinout, first-flash instructions, or EEPROM write script is to be used on the standard Mbox 2. No firmware update, EEPROM read/write, USB vendor request, reset, or bootloader experiment is authorised on the user's working 1.38 unit. The research gate still requires exact board identification, a verified original-image backup and a credible recovery route before any bench test is proposed.
