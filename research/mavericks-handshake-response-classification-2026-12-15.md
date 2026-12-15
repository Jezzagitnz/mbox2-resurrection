# Mavericks Mbox 2 handshake response classification

**Status:** Host-independent protocol helper; no USB I/O  
**Date:** 15 December 2026

## Why this change exists

The recorded Mavericks 10.3.9f4 handshake is a vendor control request with a one-byte response. The previous helper reduced the result to a Boolean, which made it impossible for callers and tests to distinguish a failed USB transfer from a successful transfer that returned an invalid byte count or a rejected response value.

`classifyMavericksFirmwareHandshake()` now distinguishes four outcomes:

- `transferFailed`: the USB API reports failure; response data is not trusted.
- `malformedResponse`: the transfer reports success but the actual returned length is not exactly one byte.
- `rejectedResponse`: exactly one byte arrived, but it is not `0x01`.
- `accepted`: exactly one byte arrived and it is `0x01`.

The legacy Boolean helper remains as a convenience wrapper for existing callers. New transport code should use the richer classification and pass the actual byte count reported by the USB API.

## Deliberate limits

This helper does not issue the request, retry it, sleep, open an interface, change an alternate setting, or decide what the Boolean request flag means. It does not infer whether the first attempt plus 30 retries means 30 or 31 total attempts. The existing 300 ms and retry constants remain separate until the original loop's exact control flow is confirmed.

The Linux 18-byte boot-status request remains a distinct transaction. It is not a substitute for, or an additional stage silently inserted into, the recorded Mavericks one-byte handshake.

## Tests

Protocol core tests cover transfer failure, zero-byte and multi-byte successful returns, accepted byte `0x01`, and rejected bytes `0x00` and `0x02`. These are pure helper tests, not evidence of hardware acceptance.
