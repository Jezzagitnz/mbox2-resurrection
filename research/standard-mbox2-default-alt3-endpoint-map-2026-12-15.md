# Standard Mbox 2 default alt-3 endpoint map — 15 December 2026

## Executive finding

The full 646-byte configuration descriptor was already captured and parsed during the 19 November read-only interface-6 session. The parsed table is preserved in:

`research/usb-control-transfer-session-2026-11-19.md`, section “Complete configuration descriptor read and offline parse”.

The raw descriptor file was saved locally as `/tmp/mbox2_configuration_descriptor.bin`; the complete parsed interface/alternate/endpoint table is in GitHub. This supersedes the earlier 15 December evidence-gap note, which incorrectly concluded that only the 9-byte header was available.

## Default standard Mbox 2 path

The original driver selects alt 3 by default (Internal clock, AC3 output disabled). Its preference mask enables interfaces 2, 4 and 5 and leaves interface 3 at alt 0.

| Interface | Alternate | Endpoint | Direction | Transfer | Max packet | Role in default path |
|---:|---:|---:|---|---|---:|---|
| 2 | 3 | `0x03` | OUT | Isochronous | 296 bytes | Playback data |
| 2 | 3 | `0x83` | IN | Isochronous | 3 bytes | Feedback |
| 4 | 3 | `0x85` | IN | Isochronous | 296 bytes | Capture stream |
| 5 | 3 | `0x86` | IN | Isochronous | 296 bytes | Capture stream |

The default configuration therefore has three active audio data endpoints (one playback, two capture) plus the playback feedback endpoint. This is consistent with the original driver's two-output/four-input channel calculation: interface 2 supplies the stereo output path; interfaces 4 and 5 supply two stereo input paths.

## Disabled and special paths

- Interface 3 alt 3 has endpoint `0x04` OUT isochronous (296 bytes) and `0x84` IN isochronous (3 bytes). It is disabled by the default preference mask.
- Interface 3 alt 6 has endpoint `0x04` OUT isochronous (192 bytes) and no IN endpoint. The legacy preference code selects alt 6 when AC3 output is enabled, but the `kAltInfo` table's lack of an alt-6 record remains an unresolved inconsistency. The descriptor proves that an interface-3 alt-6 descriptor exists; it does not prove the original service path can select it successfully.

## Linux comparison

The Linux quirk uses alt 2 for:
- interface 2 endpoint `0x03` OUT;
- interface 4 endpoint `0x85` IN.

It ignores interface 5 and does not model the complete original-driver default capture topology. The descriptor shows the same endpoint addresses on alt 2 and alt 3 for the listed PCM interfaces, but alternate-setting metadata and endpoint synchronization properties must still be respected. Linux alt 2 must not be substituted for the original driver's default alt 3 merely because the endpoint addresses overlap.

Source: https://kernel.googlesource.com/pub/scm/linux/kernel/git/torvalds/linux/%2B/b09891598557a0ef408d9a7605e72ed3c67c8c15/sound/usb/quirks-table.h

## Sample-rate request implication

The original interface wrapper obtains the active pipe after applying the alternate setting. Its sample-rate setter reads `bEndpointAddress` from the selected pipe's endpoint descriptor and uses that value in `wIndex`.

The default active data-pipe addresses are therefore known from the parsed descriptor: `0x03`, `0x85`, and `0x86`. The `0x83` feedback pipe is a separate feedback path; do not assume it is a sample-rate control target. The exact set of endpoint requests issued by the engine's sample-rate routine still needs call-graph confirmation.

## Evidence and safety

The descriptor was obtained through ordinary, non-seizing interface-6 access using a standard read-only GET_DESCRIPTOR request. No configuration, alternate setting, endpoint pipe, or device state was changed during that capture. The raw descriptor is not committed to the public project; the parsed table is retained in the research record.

No new USB request or hardware operation was performed for this 15 December analysis.


## Addendum — exact sample-rate SET_CUR target set

The engine call graph now confirms that the 48 kHz endpoint SET_CUR is sent to the three active data endpoints: `0x03`, `0x85`, and `0x86`. Feedback endpoint `0x83` is handled separately by the AsyncWrite feedback helper and is not a sample-rate SET_CUR target. See `research/standard-mbox2-default-sample-rate-request-targets-2026-12-15.md`.
