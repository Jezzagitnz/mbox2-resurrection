# CS8427-to-TUSB3200C 24-bit S/PDIF capture feasibility addendum

**Research date:** 16 December 2026  
**Scope:** public datasheet and Linux-driver source review only. No hardware access, USB requests, firmware execution, EEPROM access or writes.

## Executive finding

The CS8427 is capable of presenting received S/PDIF audio on its serial audio output as 24-bit PCM. Its data-flow register explicitly selects the AES3/S/PDIF receiver as the serial-output source, and its serial-output format register supports 24-bit resolution. The output port can operate as a slave, allowing an external device to supply its serial clocks.

This is an important positive result for the standard Mbox 2 firmware route: **the CS8427 itself is not inherently limited to 16-bit serial capture**. A candidate TUSB3200C mode-6 arrangement can, in principle, receive the CS8427's two-channel serial output on one of its three SDIN inputs.

It does **not** establish that the standard Mbox PCB actually connects the CS8427 SDOUT pin to TUSB3200C SDIN1/2/3, that the clock domains are compatible, or that the TUSB3200C DMA path preserves all 24 bits. The 24-bit acceptance gate remains open.

## 1. CS8427 data path is configurable for 24-bit S/PDIF capture

The CS8427 datasheet documents:
- a dedicated AES3/S/PDIF receiver with recovered-clock PLL;
- a serial audio output port (SDOUT, OSCLK, OLRCK);
- selection of the AES3 receiver as the serial audio output source using SPD[1:0] = 10b in Data Flow Control register 03h;
- 24-bit output resolution using SORES[1:0] = 00b in Serial Audio Output register 06h;
- serial output master/slave selection; in slave mode, OLRCK and OSCLK are inputs supplied externally.

Therefore, a standards-compliant configuration exists in which decoded S/PDIF receiver audio is emitted as 24-bit serial audio. The Linux ALSA CS8427 driver independently configures 24-bit I2S serial input/output and documents the receiver-to-serial-output routing constants.

Important distinction: the special SORES direct-copy mode (11b) is not ordinary 24-bit PCM. It carries the raw received NRZ subframe data, including V/U/C bits and a block marker, and requires the serial output clock to derive from the AES3 receiver recovered clock. A PCM capture design should investigate SORES=00b (24-bit) and the normal receiver-to-serial-output path, not mistake the direct-copy mode for 24-bit PCM.

## 2. Candidate standard Mbox 2 connection

If PCB tracing confirms the expected topology, the TUSB3200C's I2S mode 6 provides:
- SDOUT1: one stereo playback stream to the CS4392;
- SDIN1: one stereo capture stream from the CS5361;
- SDIN2: one stereo capture stream from the CS8427.

The third input SDIN3 remains available but is not required for the four-channel (two analogue + two S/PDIF) capture model if those two converters are the sources. Mode 6 is a controller capability documented by TI, not proof of the Mbox board's netlist.

The TUSB3200 I2S mode uses a shared LRCK and SCLK output for its serial data ports. All attached converters must therefore accept the same sample-frame clock and bit-clock relationship. The CS8427 can be configured as a serial-output slave, but its output LRCK must be synchronous to its appropriate master-clock domain. If incoming S/PDIF is asynchronous to the TUSB clock, sample slips or loss of lock may occur unless the Mbox clock architecture selects/reconciles the recovered clock correctly.

## 3. Clocking is the main unresolved CS8427 integration issue

The CS8427 has two relevant clock domains:
- recovered clock from its AES3/S/PDIF receiver PLL, available at RMCK;
- external OMCK, used by the output clock generator.

Its datasheet warns that data-flow and clock-source switch combinations are constrained by the internal clock routing. The startup state machine normally waits for PLL lock, and the output serial port can be clocked in master mode from the appropriate clock domain or in slave mode from external clocks.

The standard Mbox 2's external-sync behaviour must be reconstructed from the actual board and original firmware:
1. Identify whether the TUSB3200C or CS8427 provides MCLK/LRCK/SCLK in Internal clock mode.
2. Determine how the CS8427 RMCK/OMCK pins are wired and which source the firmware selects.
3. Determine whether external S/PDIF sync changes the TUSB adaptive clock generator, the CS8427 clock mux, or both.
4. Confirm the receiver-to-SDOUT data path remains stable and 24-bit in both Internal and S/PDIF sync modes.
5. Establish how loss of S/PDIF lock is signalled and how capture is muted/restarted without losing alignment.

No register values should be guessed from the generic Linux driver: that driver is a reference for CS8427 capabilities, not evidence of Digidesign's chosen configuration.

## 4. TUSB3200C receive path must still pass a separate 24-bit test

The TUSB3200 manual documents:
- I2S mode 6 with one serial output and three serial inputs;
- a 24-bit receive shift register for each SDIN;
- 24 valid data bits per time slot as a configurable codec-port format;
- DMA BPTS=10b for three bytes per time slot;
- per-channel DMA time-slot selection for SDIN1, SDIN2 and SDIN3;
- one shared codec-port BYOR bit which reverses each sample's byte order for data moved between USB endpoint buffers and the codec port.

The Mini project's TUSB3200A capture issue remains a warning, not a proven TUSB3200C limitation. In particular, its 16-bit workaround cannot be copied into this design. The shared BYOR setting creates a two-direction problem: the Mini reports playback needs BYOR enabled, while 24-bit capture was garbled with it enabled and byte-reversed but intact with it disabled. Clearing BYOR globally therefore is not an acceptable one-line capture fix.

A software repacking strategy would need to handle the affected direction at the correct point in the TUSB buffer/DMA lifecycle, meet every full-speed isochronous deadline, and preserve simultaneous playback and both capture streams. There is currently no evidence that the TUSB3200C firmware can do this without disturbing streaming. Treat it as an unproven research question, not an implementation recommendation.

## 5. Exact evidence required to close the 24-bit gate

Before any firmware design is considered viable, obtain all of the following:
- authentic board-level proof of the TUSB3200C part marking and CS8427/CS5361/TUSB pin connectivity;
- recovered original firmware settings for codec mode, serial width, DMA BPTS, slot maps, BYOR, endpoint bytes-per-sample and clock routing;
- proof that both CS5361 and CS8427 deliver 24 significant bits to the selected TUSB inputs;
- proof that USB capture payloads preserve all 24 bits, including changing low-order bits (not merely zero-extended 16-bit samples);
- simultaneous full-duplex stress evidence at the target 48 kHz mode, including internal clock and S/PDIF sync;
- a recoverable sacrificial test device and verified firmware backup/restore route before any future device write is considered.

The user's working firmware-1.38 unit remains excluded from experiments. No firmware build, USB request, EEPROM operation, reset, bootloader entry or write is authorised by this research.

## Sources

- Cirrus Logic CS8427 datasheet DS477F5: https://www.mouser.com/datasheet/2/76/CS8427_F5-30495.pdf
- Linux ALSA CS8427 register definitions: https://github.com/torvalds/linux/blob/master/include/sound/cs8427.h
- Linux ALSA CS8427 initialisation and 24-bit I2S configuration: https://kernel.googlesource.com/pub/scm/linux/kernel/git/torvalds/linux/+/8934827db5403eae57d4537114a9ff88b0a8460f/sound/i2c/cs8427.c
- TI TUSB3200 Data Manual SLAS240: https://www.keil.com/dd/docs/datashts/ti/tusb3200.pdf
- TI TUSB3200EVM2 six-channel reference guide (TUSB3200A): https://www.ti.com/lit/ug/slau062a/slau062a.pdf
