# Bounded active-claimant SIGTERM diagnostic

**Date:** 18 December 2026  
**Branch:** `mboxdiy-sigterm-research`  
**Status:** macOS CI build and static safety checks passed; no hardware test performed.

## Purpose

Test one narrow question left open by the MboxDIY source review: can a claimant that is already retrying ordinary IOUSBLib opens acquire Mbox interfaces 2 and 4 during/after a single SIGTERM-driven restart of Apple's `usbaudiod`?

The previous `launchctl bootout` attempt is not reused. SIP rejected it with error 150. The earlier SIGTERM-only test did not have an active claimant retrying at the same time, so this test changes that one variable.

## Files

- `tools/mbox2-usbaudiod-sigterm-claim.cpp`: performs ordinary `USBDeviceOpen` once and keeps that device session open for the bounded run, then retries ordinary `USBInterfaceOpen` on interfaces 2 and 4. Uses `std::chrono::steady_clock` for the post-signal deadline. Every successful interface open is closed immediately; a close failure aborts the test and triggers cleanup. It writes a ready marker before the coordinator sends the signal and waits for a signal marker before measuring the five-second acquisition window.
- `tools/mbox2-usbaudiod-sigterm-retry.sh`: checks the exact standard Mbox 2 VID/PID/product identity, one daemon PID, loaded/running launchd job, and a positive `usbaudiod` ownership observation. Builds the claimant before the service action. It requires an exact typed confirmation, starts a separate root watchdog, starts the claimant, revalidates the PID, and sends exactly one `SIGTERM` to that PID. It records the replacement PID, claimant result, process/launchd snapshots, and interface ownership before/after.
- `.github/workflows/sigterm-retry-build.yml`: build-only macOS CI. The CI run passed shell syntax, Apple-SDK C++ compilation with `-Wall -Wextra -Werror`, and static checks for prohibited USB/launchd calls. No hardware actions.

## Strict limits

This first pass does **not** send Mbox vendor requests, call `SetConfiguration`, change alternate settings, access endpoints, stream audio, use `USBInterfaceOpenSeize`, unload/disable Apple's launchd job, or change SIP. No repeated SIGTERM is sent.

The watchdog does not kill `usbaudiod`; if the coordinating process disappears and the service is absent, it only kickstarts the already-loaded Apple job. It never bootstraps an unloaded job or changes its disabled state.

The claimant opens interfaces one at a time and closes each immediately. The result means both requested interfaces accepted an ordinary open at least once inside the bounded post-signal window; it does not claim simultaneous ownership or successful audio streaming.

## Recovery evidence and limitations

The coordinator checks that a replacement daemon PID appears and that `launchctl print system/com.apple.usbaudiod` reports the job running. It retains the launchd snapshot as evidence of the service's launchd/Mach-service registration state, but does not claim to independently probe an undocumented Mach endpoint. If the daemon or launchd running state is not confirmed, the result is marked recovery-unconfirmed and the watchdog remains responsible for its bounded recovery attempt. Do not repeat the experiment after any recovery failure.

The registry ownership snapshots are retained for manual comparison. A claimant success is not assumed from a PID change or from a log message alone.

## Before any hardware run

Keep the Mbox unplugged during code review and CI. A live run is intentionally gated and requires a separate explicit user confirmation. When it is eventually time to run it, tell the user prominently:

**PLUG IN THE MBOX 2 BEFORE CONTINUING.**

The test briefly restarts Apple's shared USB audio daemon and can interrupt other USB audio devices/apps. It uses a single SIGTERM and ordinary USB interface opens only. It requires the user's sudo password through the normal prompt; no password is stored.

If this isolated test fails, that does not disprove the complete MboxDIY path. Its boot request `0xC0/0x85` and `SetConfiguration(1)` are excluded deliberately and must be assessed as separate state-changing USB operations under a new explicit warning.
