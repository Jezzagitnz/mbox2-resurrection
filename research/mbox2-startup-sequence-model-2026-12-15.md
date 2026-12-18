# Mbox 2 startup sequence model

**Status:** Pure protocol-core model; not a USB implementation  
**Date:** 15 December 2026

## Purpose

Represent the ordering recovered from the original Mavericks `initHardware()` path as a small, testable state machine. The model helps prevent future engine code from advancing before the known startup routine has returned, while preserving the exact limitation of that routine.

## Modeled order

1. Configuration 1 is established.
2. Interface 0 is rematched using ordinary access.
3. Interface 6 is rematched using ordinary access.
4. The Mavericks one-byte `FirmwareHandshake(false)` polling routine returns.
5. The sequence reaches the point where the original path calls audio-engine creation.

## Critical handshake semantics

The original `FirmwareHandshake()` returns `void`. It repeats after 300 ms only when the USB transfer succeeds and returns byte `0x01`. A transfer error or any other response ends the loop. Consequently:

- `0x01` means **retry**, not accepted/ready.
- A non-`0x01` byte ends the polling loop but is not independently proof of firmware acceptance.
- A transfer error also ends the loop.
- The caller's `initHardware()` Boolean result is not determined by this handshake return.

The model event is therefore named `firmwareHandshakeReturned`, not `firmwareHandshakeAccepted`. It records ordering only; it does not claim successful hardware initialisation.

## Failure and invalid transitions

- A caller reports `operationFailed` when a prerequisite operation outside the void handshake fails; the model enters a terminal failed state.
- Out-of-order events are rejected without changing state.
- A failed or completed sequence accepts no further events.
- The model has no implicit retry, USB reset, re-enumeration, seize fallback, or recovery behaviour.
- The original handshake's 300 ms retry behaviour is documented separately and is not implemented by this model.

## Safety boundary

This header does not call IOKit, issue control transfers, open USB interfaces, change alternate settings, or touch hardware. It is not permission to perform any such operation. A future USB adapter must use ordinary opens only and must stop if macOS denies access.

The Linux 18-byte boot-status transaction remains separate from the Mavericks one-byte handshake.

## Tests

`protocol/tests/startup_sequence_tests.cpp` verifies strict ordering, rejection of skipped steps, the handshake-return event, and terminal failure behaviour. These host-independent tests do not validate USB ownership, firmware state, LED response, or hardware initialisation.
