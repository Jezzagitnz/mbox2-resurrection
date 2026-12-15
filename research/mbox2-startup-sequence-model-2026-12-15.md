# Mbox 2 startup sequence model

**Status:** Pure protocol-core model; not a USB implementation  
**Date:** 15 December 2026

## Purpose

Represent the ordering recovered from the original Mavericks `initHardware()` path as a small, testable state machine. The model is deliberately side-effect-free. It helps prevent future engine code from creating audio engines before the known startup prerequisites have succeeded.

## Modeled order

1. Configuration 1 is successfully established.
2. Interface 0 is successfully rematched using ordinary access.
3. Interface 6 is successfully rematched using ordinary access.
4. The Mavericks one-byte firmware handshake is explicitly accepted.
5. Only then is the sequence ready for audio-engine creation.

The order reflects the currently recorded static analysis. It does not claim that modern macOS will grant ordinary access to interfaces 0 or 6, nor does it resolve how the later audio interfaces are acquired. Those remain separate feasibility and source-analysis questions.

## Failure and invalid transitions

- A caller reports `operationFailed` when an attempted prerequisite fails; the model enters a terminal failed state.
- Out-of-order events are rejected without changing state.
- A failed or completed sequence accepts no further events.
- The model has no implicit retry, USB reset, re-enumeration, seize fallback, or recovery behaviour.
- Retry timing/count remains outside this model until the original loop semantics are confirmed.

## Safety boundary

This header does not call IOKit, issue control transfers, open USB interfaces, change alternate settings, or touch hardware. It is not permission to perform any such operation. A future USB adapter must use ordinary opens only and must stop if macOS denies access.

The Linux 18-byte boot-status transaction remains separate from the Mavericks one-byte handshake. This state model represents only the latter's position in the known Mavericks startup ordering.

## Tests

`protocol/tests/startup_sequence_tests.cpp` verifies:

- strict ordering;
- rejection of skipped/out-of-order steps;
- handshake acceptance as the gate to audio-engine readiness;
- terminal failure behaviour;
- no implicit retry or post-terminal transition.

These are host-independent unit tests. They do not validate USB ownership, firmware behaviour, LED response, or hardware initialisation.
