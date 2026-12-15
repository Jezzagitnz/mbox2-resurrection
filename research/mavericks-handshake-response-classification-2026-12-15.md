# Mavericks Mbox 2 handshake response classification

**Status:** Host-independent protocol helper; no USB I/O  
**Date:** 15 December 2026

## Correction

A cross-check against the detailed disassembly record in `research/milestone-1-usb-startup-2026-12-07.md` exposed an important polarity error in the first helper draft.

The original Mavericks `FirmwareHandshake(false)` loop repeats after 300 ms only when the transfer succeeds and the returned byte is exactly `0x01`. A transfer error or any other response ends the loop. Therefore `0x01` is a **retry condition**, not an accepted/ready response.

The original routine returns `void`; its result does not determine the Boolean return from `initHardware()`. The later call to `CreateAudioEngines()` follows the handshake routine on the successful interface-rematch path. None of this proves that a modern implementation has completed firmware initialisation or that the device LEDs should change.

## Classification

The pure helper now distinguishes:

- `transferFailed`: the USB API reports failure; response data is not trusted.
- `malformedResponse`: the transfer reports success but the actual returned length is not exactly one byte.
- `retryRequested`: exactly one byte arrived and it is `0x01`; the original loop waits 300 ms and retries, subject to its retry bound.
- `pollingLoopTerminated`: exactly one byte arrived and it is not `0x01`; this ends the loop but is **not** labelled acceptance or firmware readiness.

The helper performs no I/O and does not decide how a modern adapter should handle a malformed response. It only captures the observed byte/length distinction and original retry polarity.

## Retry bound

The disassembly record describes one initial request and up to 30 retries. Keep retry count distinct from total attempts (up to 31) in any future API. The pure classifier does not implement retries, sleeping, or timeout policy.

## Linux remains separate

The Linux 18-byte boot-status exchange uses the same request type/code but a different index, length and response interpretation. Linux byte `0x01` means loading and `0x02` means ready in that separate transaction. Do not import those meanings into the Mavericks one-byte routine.

## Tests and limits

Protocol tests cover transfer failure, zero/multi-byte successful returns, retry byte `0x01`, and non-`0x01` loop termination. Startup sequence tests record only that the void handshake routine returned; they do not model a positive firmware-acceptance result.

These are host-independent source tests. They do not validate a live USB transfer, firmware state, LED response, or hardware initialisation.
