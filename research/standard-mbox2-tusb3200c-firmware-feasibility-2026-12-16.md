# Standard Mbox 2 firmware feasibility — TUSB3200C controller and channel mapping

**Research date:** 16 December 2026  
**Scope:** datasheet comparison and architecture feasibility only. No hardware access or firmware operations.

## 1. Correct controller-family distinction

The earlier component report identifies the standard Mbox 2 controller as **TUSB3200C**. The public Mbox 2 Mini firmware is written for **TUSB3200A**.

These are distinct TI device revisions with separate data manuals:
- TUSB3200 (the device family/orderable C part): TI Data Manual SLAS240, October 1999.
- TUSB3200A: TI Data Manual SLES018, October 2001, revised February 2011.

The TUSB3200C marking corresponds to the TUSB3200CPAH orderable part; TI package addenda identify its device marking as TUSB3200C. TUSB3200A orderable parts are marked TUSB3200AC. This is a useful distinction: the C marking is not evidence that the standard unit contains the same A silicon used in the Mini.

Sources:
- TUSB3200 manual: https://media.digikey.com/pdf/Data%20Sheets/Texas%20Instruments%20PDFs/TUSB3200_Man.pdf
- TUSB3200A manual: https://www.ti.com/lit/ds/symlink/tusb3200a.pdf (TI document SLES018)
- TI part/package listing: https://www.ti.com/product/TUSB3200

**Conclusion:** do not assume firmware binary compatibility between TUSB3200A and TUSB3200C. Compare register maps, boot ROM/EEPROM header rules, USB endpoint logic, codec-port modes, clock generator and silicon errata before attempting any port.

## 2. Encouraging common architectural capabilities

The TUSB3200 manual documents:
- USB 1.1 full-speed operation and USB Audio Class 1.0 compatibility;
- four DMA channels, each assignable to one isochronous endpoint;
- up to seven IN and seven OUT USB endpoints in addition to endpoint zero;
- a configurable codec port supporting AC'97, multiple I2S modes and general-purpose serial formats;
- I2S support for up to four DACs and/or three ADCs;
- 24-bit transmit and receive shift registers in I2S modes;
- 8 KiB application program RAM loaded from external EEPROM by the 8052 boot ROM;
- 24C32 and 24C64 EEPROM support.

The TUSB3200A manual independently documents a closely matching architecture: four DMA channels, up to four DACs/three ADCs in I2S modes, USB Audio Class 1.0 compatibility, and 8 KiB application RAM. These common top-level capabilities make a source-level port plausible, but they do not prove identical registers, timing, errata or firmware image formats.

## 3. Potential standard Mbox 2 serial-audio mapping

The reported standard-device converter set is:
- CS5361: stereo ADC for analog inputs;
- CS4392: stereo DAC for analog outputs;
- CS8427: stereo S/PDIF transceiver.

The CS8427 datasheet confirms that it has a serial audio output for received digital audio and a serial audio input for transmitted digital audio. If the standard Mbox 2 board routes the converter serial ports as expected, a candidate TUSB3200 codec-port mapping is:

| TUSB3200 codec-port direction | Candidate connected device | Audio channels |
|---|---|---:|
| TUSB receives serial audio (ADC-side SDIN) | CS5361 analog ADC | 2 |
| TUSB receives serial audio (ADC-side SDIN) | CS8427 S/PDIF receiver | 2 |
| TUSB transmits serial audio (DAC-side SDOUT) | CS4392 analog DAC | 2 |

That is **two stereo capture sources plus one stereo playback destination**. It aligns with the logical 4-input/2-output capability, with S/PDIF output mirroring the analog output rather than requiring a fourth independent playback channel.

The TUSB3200's documented maximum of three ADC serial inputs and four DAC serial outputs is sufficient in principle for this arrangement. A single stereo playback path and two stereo capture paths would nominally need three isochronous DMA channels if exposed as separate USB streams, within the four-channel DMA limit. The actual standard board wiring, clock topology, and DMA configuration are not yet verified.

## 4. Preliminary USB bandwidth calculation

At 24-bit, 48 kHz:
- analog capture stereo: 288 bytes/ms;
- S/PDIF capture stereo: 288 bytes/ms;
- combined four-channel capture: 576 bytes/ms;
- stereo playback: 288 bytes/ms;
- total audio payload: **864 bytes per 1 ms USB frame**, or 6.912 Mbit/s.

This is a raw payload calculation, not a completed USB schedule. Full-speed isochronous packet limits, endpoint count, transaction overhead, feedback/synchronisation, endpoint interval, buffer sizing and the 90% periodic-frame budget must all be checked. The result suggests the six logical channels are not obviously impossible at 48 kHz, but it is not yet a proof that the proposed descriptors and endpoint schedule will fit.


### 4.1 Controller endpoint-buffer capacity: a tighter constraint

The TUSB3200 and TUSB3200A manuals both document **1,832 bytes total** of USB endpoint data-buffer RAM, plus a separate 8-byte control-endpoint setup packet buffer and 128 bytes of endpoint configuration blocks. The isochronous transfer description says each isochronous endpoint uses X/Y double buffering.

That gives a useful first-order memory check for three separate 24-bit/48 kHz stereo streams (one playback, two capture):

- One stereo stream needs 48 samples × 6 bytes = **288 bytes per 1 ms USB frame**.
- X/Y double buffering needs 2 × 288 = **576 bytes per stream**.
- Three streams need 3 × 576 = **1,728 bytes**.
- That leaves only **104 bytes** of the documented 1,832-byte endpoint data-buffer RAM for any other endpoint buffering.

The same 1,728-byte figure applies if the four capture channels are combined into one four-channel endpoint (576 bytes per frame, double-buffered = 1,152 bytes) plus one stereo playback endpoint (576 bytes double-buffered), although the descriptor and DMA arrangement differs.

This makes a 24-bit/48 kHz implementation look possible at the raw endpoint-buffer level, but **tight**. It is not a full allocation proof: endpoint zero, MIDI, feedback or status endpoints, packet sizing, alignment, buffer-base restrictions and any implementation-specific reserved areas must be accounted for. If a separate feedback endpoint or MIDI buffering is required, the remaining 104 bytes may or may not be sufficient.

At 96 kHz, the same three-stream 24-bit design would require 3 × (576 × 2) = **3,456 bytes** of double-buffered endpoint data, exceeding the documented 1,832-byte pool. A different design, fewer simultaneous streams, lower sample width, or a different buffering strategy would be needed. This is a memory-capacity observation, not a claim about the maximum sample rate of the converters or controller in every possible configuration.


### 4.2 Cross-check against the standard Mbox 2's actual default descriptors

The original standard Mbox 2 descriptor audit, already preserved in the primary driver branch, identifies the default alternate-setting-3 isochronous endpoints:

| Interface | Endpoint | Direction | Descriptor maximum packet |
|---:|---:|---|---:|
| 2 | `0x03` | Playback data OUT | 296 bytes |
| 2 | `0x83` | Playback feedback IN | 3 bytes |
| 4 | `0x85` | Capture data IN | 296 bytes |
| 5 | `0x86` | Capture data IN | 296 bytes |

This lets us replace the earlier idealised 288-byte packet estimate with the actual advertised endpoint capacities. If the three audio endpoints each reserve X/Y buffers at their full 296-byte maximum, they require 3 × 296 × 2 = **1,776 bytes**.

The controller's buffer-size register is programmed in **8-byte units**, and X and Y buffers have the same allocated size. The 3-byte feedback endpoint therefore cannot be budgeted as 3 bytes per buffer: its minimum X/Y allocation is 8 × 2 = **16 bytes**. The three audio endpoints plus feedback thus require **1,792 bytes**, leaving 40 bytes.

We can now include endpoint zero using an actual hardware descriptor captured in the earlier read-only session: the Mbox 2 device descriptor reports `bMaxPacketSize0 = 8`. The TUSB3200 has separate IN0 and OUT0 endpoint configuration blocks; its control-transfer procedure requires both to be configured. If firmware uses single-buffer mode for each control direction (the economical choice, but not yet proven), their minimum allocation is another 8 + 8 = **16 bytes**. The provisional subtotal becomes **1,808 bytes**, leaving **24 bytes** in the 1,832-byte endpoint-data-buffer pool.

Provisional allocation:
- Playback X/Y: 592 bytes.
- Capture 1 X/Y: 592 bytes.
- Capture 2 X/Y: 592 bytes.
- Feedback X/Y: 16 bytes minimum (8-byte allocation granularity).
- Control OUT0 + IN0: 16 bytes if each uses single-buffer mode at the observed 8-byte EP0 maximum.
- **Total: 1,808 bytes; provisional headroom: 24 bytes.**

The 24-byte remainder is conditional on the EP0 single-buffer assumption, and does not yet account for any additional enabled endpoint buffers, firmware-reserved space or alignment gaps. If EP0 uses X/Y double buffering in both directions, it consumes 32 bytes rather than 16, leaving only 8 bytes. The exact allocation mode must be recovered from firmware or a verified image before treating this as a proven fit.

The actual descriptor's 296-byte maximum is a capacity limit, not proof that every 1 ms audio packet contains 296 bytes. The nominal 24-bit stereo payload at 48 samples/ms remains 288 bytes. The additional 8-byte descriptor headroom must be understood from the original firmware's packet/cadence logic before cloning it. The separate 8-byte setup-packet buffer is outside the 1,832-byte endpoint-data-buffer pool.

The 96 kHz capacity conclusion remains: three 24-bit stereo endpoints at 576 bytes per frame each cannot be double-buffered in the 1,832-byte pool. The original alt-3 descriptor values strengthen the case that 48 kHz was the intended operating point for this topology.

The TI manual also states that four DMA channels support isochronous streaming between USB endpoints and the codec port, and that the endpoint's data-count field represents **audio samples**, not bytes. Firmware must therefore program bytes-per-sample and time-slot routing consistently; a packet-size calculation alone is insufficient.

## 5. CS8427 significance

The CS8427 is not merely a digital connector interface: it is a stereo AES3/S/PDIF transceiver with serial audio input/output, clock recovery, channel-status buffering and support up to 96 kHz. Its recovered-clock behaviour and its connection to the TUSB3200/CS5361 clock domain may determine how external S/PDIF sync should work.

Before implementation, establish:
- whether the TUSB3200 or CS8427 is master for the audio serial clocks;
- how CS8427 recovered clock is selected and distributed;
- how loss of S/PDIF lock is reported and handled;
- whether the CS8427 receiver's serial data is wired directly to a TUSB3200 codec-port input;
- whether output S/PDIF is generated from the CS4392/TUSB playback stream or a separate serial path.

## 6. Decision update

The standard Mbox 2's reported TUSB3200C is not yet proven binary-compatible with the Mini's TUSB3200A. However, TI's TUSB3200C-family manual documents enough of the same high-level USB/audio architecture to make a **native standard-device firmware design technically plausible**:
- the required number of codec serial inputs/outputs is within the documented codec-port capability;
- three candidate USB audio streams fit within the four DMA-channel count;
- the raw 4-in/2-out 24-bit/48 kHz payload is 864 bytes per USB frame before overhead.

This is stronger than simply borrowing the Mini's stereo implementation. The right next step is a full bit-level register/errata comparison and board-level confirmation of actual pin routing; the first-pass address-map, EEPROM-header and codec-mode comparison is now documented in `tusb3200-vs-tusb3200a-register-boot-codec-comparison-2026-12-16.md`. Do not port the Mini binary or assume the Mini capture workaround applies to the standard device.

## 7. Additional TI reference design: six-channel TUSB3200A EVM

TI's own January 2003 TUSB3200EVM2 user's guide describes a six-channel USB streaming-controller evaluation board built around the TUSB3200A and a CS4228 codec. It documents:
- a preprogrammed external EEPROM used for normal internal-mode startup;
- automatic EEPROM-to-controller-memory download at power-up;
- USB enumeration as an audio device and readiness to stream;
- an analog stage with six channels;
- an external-MCU/emulator mode for development.

This is a valuable reference because it shows TI itself used the TUSB3200A for a multichannel USB audio product, rather than the Mini project's stereo-only design being the limit of the family. It is still not a direct schematic for the standard Mbox 2: the EVM uses a CS4228 codec and the A silicon, while the standard Mbox 2 is reported to use TUSB3200C with separate CS5361/CS4392/CS8427 devices.

Source: https://www.ti.com/lit/ug/slau062a/slau062a.pdf

## Safety boundary

No firmware has been run or built against the device. No USB requests, EEPROM reads/writes, reset, bootloader entry or updater operations have been performed. The user's working 1.38 device remains outside the experimental path.


### 4.3 Why the 296-byte endpoint capacity may be deliberate

The 296-byte descriptor maximum is now interpretable as a plausible 49-sample capacity for packed 24-bit stereo:

- One stereo sample frame is 2 channels × 3 bytes = 6 bytes.
- 48 frames are 288 bytes.
- 49 frames are 294 bytes.
- The next 8-byte allocation boundary is 296 bytes.

This is a **strong arithmetic fit, not yet proof of the original firmware's intent**. It explains the otherwise unexplained 8-byte difference between the nominal 48 kHz payload and the descriptor/buffer capacity without inventing an in-band header.

There is supporting USB-audio context. The Linux Mbox quirk classifies playback as an asynchronous OUT sink with a separate explicit-feedback IN endpoint; it classifies capture as synchronous. Apple's USB-audio design note says a synchronous 48 kHz endpoint should transfer exactly 48 samples per full-speed 1 ms frame, while an asynchronous 48 kHz IN source may produce 47–49 samples. That 47–49 statement is specifically about asynchronous sources, so it does **not** directly prove the packet range of this Mbox's asynchronous OUT sink. However, the explicit feedback endpoint tells the host to adapt its OUT packet cadence to the device clock, making a 49-frame capacity a plausible guard margin. The same 296-byte descriptor capacity may simply be reused for the synchronous capture endpoints, even though their nominal 48 kHz cadence is exactly 48 frames.

The TUSB3200 manual adds an important implementation detail: for isochronous endpoints, its data-count field is a **sample count**, and the endpoint's bytes-per-sample field determines the byte length. The buffer size must be at least the endpoint's maximum packet size; X and Y buffers are separately allocated, equal in size, and the size is programmed in 8-byte units. That makes a 296-byte allocation natural for a 294-byte maximum payload.

This hypothesis gives us a concrete static-analysis target in the original firmware: recover each endpoint's BPS setting, its X/Y buffer-size register values, and the per-frame sample-count handling. For the three audio data endpoints, a BPS value of 6 and a 296-byte X/Y buffer would be consistent with packed 24-bit stereo and a 49-frame ceiling. It would not, by itself, prove that every endpoint actually emits 49 frames or that the capture streams are asynchronous.

**Budget consequence:** retain 296 bytes per audio X/Y buffer in the conservative allocation. Do not reduce the buffer to 288 merely because the nominal 48 kHz packet is 288 bytes; doing so could remove the one-frame margin required by asynchronous playback feedback. The 24-byte remaining budget from section 4.2 is still conditional on single-buffered EP0 and no other reserved endpoint buffers.

Sources:
- TI TUSB3200 manual, isochronous DMA sample-count semantics and X/Y buffer allocation: https://www.keil.com/dd/docs/datashts/ti/tusb3200.pdf
- Apple TN3190, synchronous/asynchronous packet cadence and explicit feedback: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations
- Linux Mbox quirk field interpretation in this repository: research/linux-mbox2-quirk-field-semantics-2026-12-15.md


### 4.4 Direct cross-check against the public Mbox 2 Mini firmware

The 49-frame interpretation now has a concrete source-code analogue in the public Mini firmware (upstream revision `73a0d66e646c79b3ff3a406618f5b32c05aebe04`):

- `firmware/src/descriptors.c` defines playback `MAX_PACKET` as **294 bytes**, explicitly documented as 49 frames × 2 channels × 3 bytes.
- The same file defines capture `REC_MAX_PACKET` as **196 bytes**, explicitly documented as 49 frames × 2 channels × 2 bytes.
- `firmware/src/audio.h` allocates the playback X/Y buffers at **296 bytes each** (at least the 294-byte packet maximum, rounded to an 8-byte multiple), and capture X/Y buffers at **200 bytes each** (at least 196 bytes, also an 8-byte multiple).
- `firmware/src/audio.c` configures the endpoint bytes-per-sample field from the actual frame width and assigns separate DMA channels to playback and capture.

This is stronger than the arithmetic coincidence alone: the Mini author explicitly uses a 49-frame packet ceiling and rounds the TUSB3200A's buffer allocation up to the next 8-byte unit. It supports the interpretation that the standard Mbox's 296-byte descriptor capacity may reflect a similar 49-frame ceiling plus alignment-sized headroom. It still does not prove the standard firmware uses the same descriptor/buffer convention, and the Mini uses TUSB3200A rather than the standard unit's reported TUSB3200C.

The same source also demonstrates why codec-port mode 6 cannot be mapped from controller capability alone. On the **Mini board**, `audio.c` reports CS5361 capture on pin 39 / SDIN2, pin 38 / SDIN1 unconnected, and pin 40 held low. Its capture DMA uses channel 2 and only the top 16 bits of each ADC sample because the author measured a TUSB3200A DMA/byte-order limitation for 3- and 4-byte capture samples. Those are Mini-specific board and silicon observations; they must not be copied to the standard Mbox 2. The standard board's CS8427/S/PDIF routing and its TUSB3200C capture behaviour remain unverified.

**Revised static target:** when the authentic standard firmware image is available, compare its descriptor constants with the Mini's explicit 49-frame values, then recover the endpoint BPS fields, X/Y sizes and DMA channel/slot assignments. In particular, determine whether standard capture is 24-bit packed data, whether both capture interfaces are fed by separate codec-port inputs, and how S/PDIF is clocked. Do not infer any of those answers from the Mini source.

Source files:
- https://github.com/ItsMeATaco/mbox2-mini-open-firmware/blob/main/firmware/src/descriptors.c
- https://github.com/ItsMeATaco/mbox2-mini-open-firmware/blob/main/firmware/src/audio.h
- https://github.com/ItsMeATaco/mbox2-mini-open-firmware/blob/main/firmware/src/audio.c


## 8. Mandatory 24-bit capture acceptance gate

**A firmware route that exposes only 16-bit capture is not acceptable for the standard Mbox 2. Genuine 24-bit capture is a hard go/no-go requirement.** Do not present the Mini firmware's current capture implementation as a candidate solution unless its 16-bit restriction is removed and validated for the target silicon and board.

The Mini source's 16-bit choice is explicitly tied to its author's statement that the codec port cannot byte-reverse 24-bit input. That is a concrete implementation warning, but it is not yet proof that the standard Mbox 2 cannot deliver 24-bit capture:

- The TUSB3200/TUSB3200A documentation describes a 24-bit receive shift register for each I2S SDIN and explicitly lists 16-, 18-, 20- and 24-bit transfers.
- The DMA time-slot high-byte register includes BPTS, with `10b` selecting 3 bytes per time slot; the DMA time-slot map is independently programmable for each channel.
- The codec-port `BYOR` control reverses each audio sample's byte order when DMA moves data between the endpoint buffer and codec port. The manual documents this as a control bit, but the Mini author reports a practical limitation for 24-bit input on their TUSB3200A setup. The exact failing condition—silicon behaviour, selected mode, byte packing, slot configuration or firmware implementation—has not yet been isolated.
- The standard device is reported to use TUSB3200C, not TUSB3200A. A package/revision label alone does not establish that the relevant DMA/BYOR behaviour differs.

**Required proof before firmware feasibility can be called a GO:**
1. Establish from the standard board and silicon documentation whether its TUSB3200C can receive 24 serial bits per channel on the relevant SDIN pin(s) in the selected codec-port mode.
2. Establish a correct 24-bit DMA transfer configuration, including BPTS=3 where appropriate, slot masks, byte order and USB sample packing. Do not assume BYOR works identically for 24-bit samples just because the register is documented.
3. Establish that the CS5361 path and CS8427 S/PDIF receive path can each feed the required 24-bit samples into the selected TUSB inputs without truncation. This needs board-level net tracing and codec-format/clock configuration evidence.
4. Establish that the USB descriptors advertise 24-bit subframes and that the actual packet payload preserves all 24 meaningful bits per sample. A 24-bit descriptor or a 3-byte DMA setting alone is not proof of end-to-end 24-bit resolution.
5. If static evidence cannot settle this, require a non-destructive bench proof on a sacrificial/recoverable target before approving any firmware write to the user's working device. A suitable proof must capture known 24-bit patterns or a high-resolution analog test signal and demonstrate that the low eight bits are not zeroed, discarded or fabricated by sign extension.

Until these conditions are met, classify the firmware route as **UNPROVEN / NO-GO FOR IMPLEMENTATION**, not as a viable fallback. Continue static research only. The user’s working 1.38 unit remains protected; no firmware build, flash, EEPROM operation or experimental USB transaction is authorised by this research note.

TI documentation references:
- TUSB3200 I2S 24-bit receive shift registers and supported word widths: https://www.keil.com/dd/docs/datashts/ti/tusb3200.pdf
- TUSB3200A DMA BPTS and byte-order register descriptions: https://www.ti.com/lit/ds/sles018b/sles018b.pdf


## 9. Exact Mini capture-DMA failure mode and a possible software byte-swap experiment

A closer line-by-line review of the Mini author's current `firmware/src/audio.c` materially sharpens the 24-bit question. The source comment records measured behaviour, not just a generic limitation:

- The Mini configures codec-port I2S with 24 data bits per slot and enables `BYOR` for the shared codec-port configuration.
- On capture DMA channel 1, the author reports garbled output (described as a word mixing two samples or one byte appearing three times).
- With `BYOR` enabled, 3- and 4-byte capture samples repeat one byte; 2-byte capture works.
- With `BYOR` disabled, complete samples are received, but in big-endian byte order.
- The implemented workaround therefore selects DMA channel 2 and transfers only the top 16 bits of each 24-bit ADC sample.
- The Mini's own ADC wiring is pin 39 / SDIN2; its pin 38 / SDIN1 is unconnected and pin 40 is held low.

**New candidate to investigate:** the reported `BYOR off` result suggests the 24-bit receive shift register and DMA may preserve all three bytes, with the failure confined to hardware byte reversal (and possibly DMA channel choice), rather than an absolute inability to receive 24-bit samples. A firmware implementation could potentially receive complete 3-byte samples in big-endian order and reverse the three bytes per sample in software before placing them in the USB IN packet. This is only a hypothesis: the Mini source does not implement or validate that workaround, and its observed channel-1 corruption must be distinguished from channel-2 behaviour.

The next static/bench questions are now specific:
1. Does TUSB3200C (the standard Mbox controller) exhibit the same BYOR-on 3-byte capture defect, or does the original TUSB3200 silicon behave differently from TUSB3200A?
2. Does channel 2 with `BYOR` disabled deliver three stable, correctly aligned bytes for every left/right sample, with no missing or duplicated low byte?
3. Can the 8051 firmware copy/byte-swap the capture payload at 48 kHz within the available frame-time and code/data-memory constraints, without missing USB isochronous deadlines?
4. Can the codec-port configuration keep the playback path's required byte order while capture uses the no-reversal path? If BYOR is a shared port setting, determine whether software correction is viable without disturbing playback.
5. Confirm the same behaviour independently for the standard board's CS5361 and CS8427 capture inputs; the Mini has only the CS5361 route.

This is a meaningful lead, not a pass: it identifies a possible route to genuine 24-bit capture that the Mini firmware author did not implement. The mandatory acceptance gate remains unchanged. No 16-bit fallback is acceptable, and no firmware implementation or device experiment is authorised until the standard-silicon path and safe recovery plan are established.

Primary source reviewed: `ItsMeATaco/mbox2-mini-open-firmware`, revision `73a0d66e646c79b3ff3a406618f5b32c05aebe04`, `firmware/src/audio.c` lines 1–30 and 427–444; `firmware/src/descriptors.c` lines 21–22 and 69–75.


### 9.1 Critical qualification: BYOR is shared with playback

The Mini source's full top-of-file explanation adds an important constraint to the software byte-swap hypothesis:

- Its playback path requires `BYOR` ON; the author says playback with `BYOR` off is garbage.
- Its capture path with `BYOR` ON repeats a byte for 3- and 4-byte samples.
- With `BYOR` OFF, capture returns complete samples in big-endian order.
- The firmware defines one codec-port format value containing `CPTCNF3_BYOR`, and applies that codec-port configuration to the shared port. The TI TUSB3200 manual defines BYOR as a bit in the codec-port configuration register (CPTCNF2), applying to data moved to/from the USB endpoint buffer; it is not a per-DMA-channel byte-order control.

Therefore, simply clearing BYOR is not a viable drop-in fix: it fixes the observed capture byte ordering but breaks the Mini's measured playback path. The earlier proposed software byte swap remains possible only if the firmware can compensate for both directions without missing real-time deadlines. Candidate approaches requiring separate proof include:
1. CPU pre-processing of playback OUT packets into the byte order expected by the DAC before DMA consumes them, while capture DMA runs with BYOR off.
2. A different controller mode/port configuration that separates the directions, if the silicon actually supports it (not established by the manuals reviewed).
3. A TUSB3200C-specific difference that avoids the Mini's observed defect while retaining BYOR for both directions.

The Mini source also says capture runs continuously from boot and warns that restarting capture DMA at run time can break recording until reboot. Its DMA channel 2 is configured for two-byte capture; playback uses DMA channel 0 with three-byte slots. The source's measured capture workaround is therefore not just a descriptor choice: it is tied to DMA channel selection, shared codec-port format and lifecycle behaviour.

**Updated assessment:** the BYOR-off observation still shows that the receive path can produce complete 3-byte samples in a different byte order under the Mini author's tested conditions, but it does not yet provide a practical simultaneous full-duplex 24-bit solution. A software-compensation design must account for the shared BYOR bit and both data directions. The mandatory 24-bit gate remains NO-GO until that is demonstrated end-to-end on the standard TUSB3200C architecture.

Primary source: `ItsMeATaco/mbox2-mini-open-firmware`, current `firmware/src/audio.c` lines 1–30, 93–99, 427–444, 536–553. Controller reference: TI TUSB3200 Data Manual, CPTCNF2.BYOR definition.


### 9.2 Codec and controller identity cross-check

Two additional primary-source checks help narrow the hardware question without proving the Mbox board routing:

- Cirrus Logic's CS5361 datasheet states that the ADC generates 24-bit left/right values in serial form and supports both I2S and left-justified formats. Its serial interface has 24 data bits per channel. This confirms the analogue ADC itself is not inherently limited to 16-bit output; it does not prove that all bits reach the TUSB controller or USB host.
- TI's package addendum distinguishes the orderable `TUSB3200CPAH` from `TUSB3200ACPAH`. Distributor/manufacturer records identify the former as the TUSB3200 and the latter as the TUSB3200A family. This supports treating the original TUSB3200 and TUSB3200A as distinct controller variants, but it does not identify the exact chip fitted to the user's Mbox board. A board marking or BOM is still required before assigning the standard device to a specific silicon revision/package.

The CS5361 serial-format capability makes the next board-level questions concrete: its I2S/LJ strap, M/S clock role, SDOUT connection, and the TUSB codec-port LRCK/SCLK source must all agree. If the CS5361 is configured as a slave, the controller or another clock master must supply MCLK, LRCK and SCLK; if it is master, the TUSB codec-port clock-direction settings must instead be compatible. No schematic or measured standard-board netlist currently proves which arrangement Digidesign used.

Sources:
- Cirrus Logic CS5361 datasheet: https://www.cirrus.com/docs/ds/cs5361-datasheet.pdf
- TI TUSB3200 package option addendum: https://pdf.dzsc.com/TUS/TUSB3200.pdf#page=93
- TI TUSB3200CPAH product record: https://www.digikey.com/en/products/detail/texas-instruments/TUSB3200CPAH/381898

**Status:** analogue conversion hardware is capable of producing 24-bit serial samples, and the TUSB3200 family documents 24-bit I2S receive. The remaining proof is the real board wiring/clock configuration plus an intact three-byte DMA path and compatible simultaneous playback. No end-to-end 24-bit capture claim is made.


### 9.3 CS8427 can provide 24-bit PCM on its serial output — 16 December

The separate CS8427 datasheet review closes one component-level uncertainty for the S/PDIF capture path:

- Data Flow Control register 03h selects the AES3/S/PDIF receiver as the Serial Audio Output source with `SPD[1:0] = 10b`.
- Serial Audio Output register 06h supports ordinary 24-bit output with `SORES[1:0] = 00b`.
- The output port can be configured as a slave, accepting OLRCK and OSCLK from an external clock master.
- The special direct-copy setting (`SORES=11b`) is not ordinary 24-bit PCM; it exposes raw received NRZ subframe data, including V/U/C bits, and requires output clocking from the recovered AES3 clock.

This makes a candidate TUSB3200C mode-6 mapping technically credible at the converter level: CS5361 stereo analogue capture on one SDIN, CS8427 stereo S/PDIF capture on another SDIN, and CS4392 playback from SDOUT1. It does not prove the actual Mbox PCB connects those pins or that the clock domains can be reconciled. In particular, the CS8427 warns that its receiver-recovered clock and externally supplied slave-mode serial clocks must be synchronous; external S/PDIF sync behaviour remains a key board/firmware question.

The full evidence and clocking analysis is in [CS8427-to-TUSB3200C 24-bit S/PDIF capture feasibility](cs8427-tusb3200c-24bit-spdif-capture-feasibility-2026-12-16.md).

Sources:
- CS8427 datasheet DS477F5: https://www.mouser.com/datasheet/2/76/CS8427_F5-30495.pdf
- Linux ALSA CS8427 register definitions: https://github.com/torvalds/linux/blob/master/include/sound/cs8427.h
- Linux ALSA CS8427 initialisation: https://kernel.googlesource.com/pub/scm/linux/kernel/git/torvalds/linux/+/8934827db5403eae57d4537114a9ff88b0a8460f/sound/i2c/cs8427.c

**Assessment:** positive component capability evidence for S/PDIF capture, but no change to the mandatory end-to-end 24-bit gate. The standard board netlist, clocking, TUSB DMA byte order and USB payload still require proof. No firmware was built or run and no hardware was accessed.


### 9.4 TI TUSB3200A errata check — no published 24-bit BYOR capture erratum found

I checked TI's official TUSB3200A errata (SLEZ016, March 2011) after the Mini project's report of corrupted 3-byte capture with BYOR enabled.

The published errata list several unrelated issues, including:
- AC'97 2.0 recording below 48 kHz requires uniformly spaced valid input frames;
- AC'97 valid-tag behaviour when streaming stops;
- a specific 16-bit mono recording corruption in I2S/general-purpose/AIC modes if DMA is enabled before the controller's soft PLL has locked;
- AC'97 2.0 limitations with multiple codecs.

The errata do **not** list the Mini project's reported 24-bit/3-byte BYOR capture corruption. The 16-bit mono slot-0 erratum is a different condition and must not be used to explain the Mini result. It does, however, reinforce that controller PLL-lock sequencing can affect capture correctness: recover the standard firmware's clock/PLL-lock and DMA-enable order rather than enabling capture DMA speculatively.

This is not proof that TUSB3200A has no other undocumented silicon issue, and it says nothing definitive about the original TUSB3200C. No public TUSB3200C errata specific to the observed 24-bit capture behaviour was found in this pass.

Source: TI, TUSB3200A Errata SLEZ016: https://www.ti.com/lit/er/slez016/slez016.pdf

**Assessment:** no published TI erratum explains the Mini's 24-bit BYOR capture failure. Keep the root cause open: controller revision, DMA channel selection, codec-port framing/clocking, firmware timing, and the shared BYOR path all remain candidates. The 24-bit gate is unchanged.


### 9.5 Linux's standard Mbox 2 quirk explicitly defines 24-bit USB playback and capture

A review of current upstream Linux `sound/usb/quirks-table.h` found a highly relevant standard-device entry for VID:PID `0x0dba:0x3000`:

- Interface 2, alternate setting 2, endpoint `0x03`: `SNDRV_PCM_FMTBIT_S24_3BE`, 2 channels, 48 kHz.
- Interface 4, alternate setting 2, endpoint `0x85`: `SNDRV_PCM_FMTBIT_S24_3BE`, 2 channels, 48 kHz.
- Interface 5 is explicitly ignored by this Linux quirk.
- Interface 6 is treated as MIDI.

This is much stronger than a generic controller capability: Linux has a device-specific definition for the **standard full-size Mbox 2** which exposes 24-bit, three-byte stereo PCM in both USB directions. It is independent of the Mbox 2 Mini's TUSB3200A firmware experiment.

The precise scope matters. The Linux quirk defines one stereo playback stream and one stereo capture stream, not four simultaneous capture channels. The Mbox 2's additional S/PDIF inputs may be selected/routed into the stereo capture stream, or may depend on the separate interface 5 path which this Linux driver ignores. This source alone does not establish four simultaneous USB capture channels, nor does a format declaration prove the analogue converter's low eight bits are nonzero in every mode. However, it is strong evidence that 24-bit transport on the standard Mbox 2 is not merely hypothetical.

The Linux boot quirk also documents the stock device's boot/format path:
- expects the pre-boot configuration descriptor total length to be 646 bytes;
- polls a vendor control request until the response byte changes from BOOT_LOADING (1) to BOOT_READY (2), waiting 500 ms between polls, with up to ten attempts;
- refreshes the device descriptor after the boot transition;
- resets the USB configuration;
- sends three class-specific 3-byte sample-rate requests for endpoint indices `0x85`, `0x86` and `0x03`, using 48,000 Hz;
- reports the device as 24-bit / 48 kHz.

**Safety and interpretation:** this is reverse-engineering evidence only. The Linux sequence includes configuration reset and control writes; none of those operations is authorised for the user's working device, and this is not a proposed sequence to execute. The Linux request tuple (`bmRequestType=0x85`, `bRequest=0xc0`, 18-byte response) must not be conflated with the separately reverse-engineered one-byte firmware handshake (`bmRequestType=0xc0`, `bRequest=0x85`). Their purposes and call contexts need to be reconciled from the original boot lifecycle before any code is written.

Sources:
- Linux device-specific format definition: https://github.com/torvalds/linux/blob/master/sound/usb/quirks-table.h
- Linux boot and 48/24 setup: https://github.com/torvalds/linux/blob/master/sound/usb/quirks.c
- Linux upstream mirror, Mbox 2 quirk entry: https://kernel.googlesource.com/pub/scm/linux/kernel/git/torvalds/linux/+/141b164bbe186423e295b139e40e8e2d11cf1341/sound/usb/quirks-table.h

**Assessment update:** this significantly improves confidence that the standard Mbox 2's native USB audio path carries 24-bit PCM. It does not yet prove a replacement class-compliant firmware implementation can preserve all 24 capture bits with full-duplex stability. Keep the end-to-end 24-bit gate open, but raise the firmware path's priority for targeted investigation.
