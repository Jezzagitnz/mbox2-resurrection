# Alt-3 endpoint descriptor evidence — resolved, 15 December 2026

<badge>Supersedes the earlier evidence-gap conclusion</badge>

The earlier version of this note incorrectly concluded that the complete descriptor was unavailable. A full 646-byte configuration descriptor had already been captured and parsed in the 19 November session. The parsed interface/alternate/endpoint table is preserved in `research/usb-control-transfer-session-2026-11-19.md`.

See the corrected, focused result:
- `research/standard-mbox2-default-alt3-endpoint-map-2026-12-15.md`

## Confirmed default alt-3 endpoint map

The original driver selects alt 3 for the standard Mbox 2 default (Internal clock, AC3 off). Its default enabled interfaces are 2, 4 and 5:

| Interface | Alternate | Endpoint | Direction | Transfer | Max packet | Role |
|---:|---:|---:|---|---|---:|---|
| 2 | 3 | `0x03` | OUT | Isochronous | 296 bytes | Playback data |
| 2 | 3 | `0x83` | IN | Isochronous | 3 bytes | Feedback |
| 4 | 3 | `0x85` | IN | Isochronous | 296 bytes | Capture |
| 5 | 3 | `0x86` | IN | Isochronous | 296 bytes | Capture |

Interface 3 alt 3 has endpoints `0x04` OUT (296 bytes) and `0x84` IN (3 bytes), but interface 3 is disabled by the default preference mask. Interface 3 alt 6 has endpoint `0x04` OUT (192 bytes), no IN endpoint; the legacy code's AC3 alt-6 selection remains inconsistent with the 12-record `kAltInfo` table and requires separate reconciliation.

## Linux distinction

Linux's quirk selects alt 2 and uses interface 2 endpoint `0x03` OUT plus interface 4 endpoint `0x85` IN, while ignoring interface 5. The parsed descriptor shows overlapping endpoint addresses across alt 2 and alt 3, but this does not make the alternate settings interchangeable. The original driver default is alt 3 and uses interface 5 as an additional capture path.

## Remaining question

The endpoint addresses are now known. The remaining static task is to trace the engine's sample-rate routine and confirm which of the active data endpoints receive endpoint `SET_CUR` requests. Do not assume the separate feedback endpoint `0x83` receives a sample-rate request.

No new USB request or hardware operation was performed for this correction.
