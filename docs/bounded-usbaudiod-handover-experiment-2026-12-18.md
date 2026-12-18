# Historical usbaudiod launchctl bootout experiment

**Status: ABANDONED — blocked by System Integrity Protection (SIP). Do not run or retry.**

**Date:** 18 December 2026

## What was attempted

A bounded diagnostic was prepared to test whether stopping the Apple `system/com.apple.usbaudiod` launchd job would permit ordinary IOUSBLib opens of Mbox 2 interfaces 2 and 4. The claimant and coordinator compiled, and the shell passed syntax checks.

The live attempt stopped at the first `launchctl bootout` operation. The captured error was:

```text
Boot-out failed: 150: Operation not permitted while System Integrity Protection is engaged
```

This happened before the claimant ran. No interface-open attempt was made by that script, and no USB interface ownership handover was demonstrated.

## Decision

- Do not retry `launchctl bootout`.
- Do not disable SIP or reduce Startup Security to make it work.
- The bootout coordinator and its build workflow were removed from the active `mboxdiy-sigterm-research` branch.
- This experiment is not a production ownership strategy.

The failed bootout result does not test the separate MboxDIY mechanism. MboxDIY sends SIGTERM to the verified `usbaudiod` process and relies on launchd to restart it while its audio plug-in is already retrying ordinary interface opens. That is being evaluated separately in the [bounded active-claimant SIGTERM diagnostic](../research/mbox2-bounded-sigterm-retry-diagnostic-2026-12-18.md).

## Safety boundary

No SIP or Startup Security change is authorised. Any future live SIGTERM diagnostic requires a separate explicit warning, a connected standard Mbox 2, a single verified process ID, an independent recovery watchdog, and confirmation that Apple's service returns. It must not use `bootout`, `disable`, `kill -9`, or a seize API.
