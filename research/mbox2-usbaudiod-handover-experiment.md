# One-shot usbaudiod handover diagnostic

## Purpose

This is an opt-in experiment for the Mbox 2 ownership conflict. macOS may attach
`usbaudiod` to the Mbox audio interfaces even though the native driver does not
publish usable streams. The experiment asks whether one controlled termination
releases those interfaces long enough for a separate Mbox process to acquire
them through ordinary (non-seizing) opens.

## Safety boundary

- Default invocation is read-only.
- `--restart` requires an explicit interactive confirmation.
- It sends one `SIGTERM` to exactly one PID found by `pgrep -x usbaudiod`.
- It refuses to signal if zero or multiple matching processes are found.
- It verifies that the Mbox 2 is present in the USB inventory and rechecks the
  original service PID immediately before signalling.
- It waits up to 20 seconds for a different PID, as evidence that the service
  restarted, while polling IORegistry twice per second for ownership changes.
- It saves full interface snapshots whenever the `UsbExclusiveOwner` lines
  change, plus complete before/after snapshots.
- It does not open USB interfaces, issue Mbox control requests, change alternate
  settings, reset/re-enumerate the device, seize interfaces, install a helper,
  create a launch daemon, or modify SIP/system security settings.
- It does not repeatedly terminate the service.

Restarting `usbaudiod` can interrupt other USB audio devices and audio apps.
Close audio applications and save work before the opt-in restart. Verify that
system audio recovers afterwards.

## Usage

Read-only snapshot:

```sh
bash tools/mbox2-usbaudiod-handover.sh --inspect
```

Opt-in one-shot restart (do not run until the user has explicitly approved the
hardware operation and is ready for the system-wide audio interruption):

```sh
bash tools/mbox2-usbaudiod-handover.sh --restart
```

Logs are written under:

```
~/Library/Logs/Mbox2-usbaudiod-handover/<timestamp>/
```

The before/after registry snapshots and any intermediate ownership-change
snapshots are evidence, not proof of successful interface acquisition. Polling
may still miss a very short ownership window; this first experiment does not
attempt to open an interface during the restart. A new `usbaudiod` PID proves only that a process with a
different PID appeared. It does not prove that launchd policy, interface
ownership, or other USB audio devices recovered correctly.

## Stop conditions

Do not proceed to interface acquisition if the service does not restart, if
multiple service processes are present, or if the ownership snapshots are
ambiguous. A successful restart is only the first gate. The next separately
approved operation would be a bounded ordinary open/close test of one required
interface, with no seize path.
