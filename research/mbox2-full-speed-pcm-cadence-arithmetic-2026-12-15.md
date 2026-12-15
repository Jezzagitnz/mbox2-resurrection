# Generic full-speed PCM cadence arithmetic helper

**Status:** Pure host-independent arithmetic utility; not wired to USB  
**Date:** 15 December 2026

## Purpose

The Mbox 2 is a USB full-speed device, so its bus frame cadence is not the Eleven Rack's high-speed 125 microsecond microframe cadence. A future Mbox isochronous scheduler will need to translate a validated sample format and endpoint service interval into a bounded per-interval payload size.

This change adds a generic rational cadence accumulator. It accepts all profile inputs from its caller and makes no assumptions about Mbox endpoint addresses, channel count, packed sample format, maximum packet size, alternate setting, or transfer class.

## Arithmetic

For a service interval expressed in microseconds:

`sampleFrames = floor((phase + sampleRateHz * intervalUs) / 1,000,000)`

The remainder becomes the next interval's phase. This distributes fractional sample frames across intervals without floating-point drift. Payload bytes are:

`sampleFrames * channels * bytesPerSample`

The caller supplies `maxPayloadBytes`; if a calculated payload exceeds it, the helper reports capacity failure and leaves the phase unchanged.

## Synthetic test cases

The unit tests use a deliberately generic stereo, three-byte-per-sample profile to verify arithmetic:

- 44.1 kHz over 1,000 one-millisecond intervals yields exactly 44,100 sample frames, distributed as 900 intervals of 44 frames and 100 intervals of 45 frames (264-byte and 270-byte stereo payloads respectively for the synthetic six-byte sample frame).
- 48 kHz over one-millisecond intervals yields 48 frames per interval (288 bytes for the synthetic six-byte sample frame).
- Capacity failure does not advance the phase accumulator.
- Invalid zero/null inputs are rejected.

These are arithmetic fixtures only. They are **not** confirmation that the original Mbox driver uses this exact PCM layout, that the device supports these profiles on every endpoint, or that any particular endpoint's maximum packet size is sufficient.

## Integration requirements still open

Before a USB adapter can use this helper, it must obtain and validate from the actual Mbox descriptor and original-driver evidence:

1. interface number and alternate setting;
2. endpoint address and transfer type;
3. endpoint service interval and maximum packet size;
4. sample rate, channel count, and bytes per sample for that stream;
5. synchronisation/feedback behaviour and any required rate-control transaction.

Do not copy Eleven Rack high-speed timing constants. Do not invent Mbox endpoint constants. The helper does not submit USB transfers, select alternates, open interfaces, perform control requests, or access hardware.

## Safety and scope

The helper is pure C-compatible code. It performs no allocation, I/O, waiting, logging, or USB operation. It is not called from the HAL real-time callback and is not yet connected to an engine. Ordinary USB access only remains mandatory; no seize fallback, reset/re-enumeration, DriverKit or SIP changes are introduced.
