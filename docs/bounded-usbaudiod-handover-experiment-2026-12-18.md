# Bounded usbaudiod ownership handover experiment

**Status:** local compile and GitHub Actions build check passed; not hardware-tested.

## Purpose

The Mbox 2 audio interfaces may be exclusively owned by Apple's `usbaudiod` process. Ordinary `USBInterfaceOpen` then returns an ownership error. This experiment tests whether a short, controlled launchd handover allows an ordinary open of interfaces 2 and 4, and whether those handles remain open when Apple's service is restarted.

This is a one-shot diagnostic, not the production architecture and not a recommendation to terminate Apple's audio service as a permanent ownership strategy.

## What it does

1. Confirms the standard Mbox 2 (VID `0x0DBA`, PID `0x3000`), exactly one running `usbaudiod`, and the expected system launchd job.
2. Compiles a small IOUSBLib claimant before changing service state.
3. Captures pre-test process, launchd and interface-owner snapshots.
4. Starts an independent root watchdog before the handover.
5. Uses `launchctl bootout system/com.apple.usbaudiod`; it does not edit or disable Apple's plist.
6. Immediately attempts ordinary `USBInterfaceOpen` on interfaces 2 and 4, with a five-second acquisition deadline.
7. Retains successful interface handles while restoring `usbaudiod`.
8. Waits for the claimant to close/release its handles, then captures post-restart interface ownership.
9. The watchdog attempts launchd bootstrap/kickstart recovery if the coordinator disappears or exceeds its recovery window.

## Explicit non-goals

- No `USBInterfaceOpenSeize` or other seize/force path.
- No USB control requests, firmware handshake, configuration changes, alternate-setting changes, endpoint reads/writes, or audio streaming.
- No SIP/security changes, kernel extension, DriverKit extension, persistent helper, launchd override, or modification of Apple system files.
- Does not open interface 5 in this first test.

## Files

- `tools/mbox2-usbaudiod-interface-claim.cpp`: ordinary IOUSBLib interface claimant. It writes a status file and retains successful handles for 12 seconds.
- `tools/mbox2-usbaudiod-bounded-handover.sh`: coordinator and independent watchdog mode.

Run from the normal user account, not from a root shell:

```bash
bash tools/mbox2-usbaudiod-bounded-handover.sh --run
```

The script requires a typed confirmation and an interactive sudo authentication before any launchd action. It writes timestamped evidence under `~/Library/Logs/Mbox2-usbaudiod-handover/`.

## Interpretation

- `ACQUIRED_2_AND_4`: both ordinary interface opens succeeded. Compare the before/after `UsbExclusiveOwner` entries to see whether Apple's service coexists with retained handles.
- `PARTIAL_2` or `PARTIAL_4`: only one interface opened; useful diagnostic evidence, not a usable duplex path.
- `ACQUISITION_FAILED`: neither interface opened.
- `RECOVERY_FAILURE`: stop all further testing and restore Apple's audio service before doing anything else.

A successful open does not prove that alternate settings, clocking, 24-bit capture, or streaming work. Those remain separate later milestones.

## Risks and limitations

Stopping `usbaudiod` can briefly interrupt other USB audio devices and audio applications. The watchdog is an independent recovery safeguard, not a guarantee against OS failure, power loss, or a broken launchd state. Verify that `usbaudiod` is running again and other USB audio devices recover before continuing normal audio work.

The claimant and coordinator are new code. The claimant compiled locally with `-Wall -Wextra -Werror`, the coordinator passed `bash -n` and its harmless `--help` mode, and the GitHub Actions build-only workflow passed. Neither component has been exercised against live hardware. Do not treat a successful build as proof that the handover or recovery will succeed.
