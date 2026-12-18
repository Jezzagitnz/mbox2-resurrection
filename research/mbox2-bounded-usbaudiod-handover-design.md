# Bounded usbaudiod stop / Mbox claim / restore experiment

## Goal

Test whether a normal-user Mbox 2 process can acquire the required audio
interfaces while Apple's `usbaudiod` job is deliberately stopped, then retain
those interfaces after the Apple service is started again.

The experiment is bounded and opt-in. It is not an installer and does not
create a persistent launch daemon.

## Agreed sequence

1. Positively identify the standard Mbox 2 (VID `0x0DBA`, PID `0x3000`).
2. Identify the exact launchd job responsible for `usbaudiod`.
3. Obtain explicit administrator authorisation.
4. Start an independent recovery watchdog before changing launchd state.
5. Stop the exact identified job and verify that its process has exited.
6. Start a hard five-second acquisition deadline.
7. Immediately attempt ordinary (non-seizing) opens of audio interfaces 2 and 4.
8. Keep successful interface handles open across service restoration.
9. Restore the exact launchd job immediately after acquisition completes, or
   automatically at the five-second deadline.
10. Verify service recovery and inspect interface ownership while the claim
    process still holds its handles.
11. On user cancellation or test exit, close all acquired handles.

The five seconds are a maximum total stopped-service window, not a delay before
attempting acquisition. Acquisition begins as soon as the service is confirmed
stopped.

## Important implementation constraint

Do not guess the launchd label or plist. The previous experiment sent SIGTERM
and observed launchd immediately start a replacement process. The next design
must use the exact service job identity and a reversible stop/start operation.

The first implementation step is therefore read-only discovery:
`tools/mbox2-usbaudiod-launchd-inspect.sh`.

Its output must be reviewed before any `bootout`, `bootstrap`, or other
service-control operation is implemented or run. A matching process name or
bundle identifier alone is not proof that a particular launchd job can safely
be booted out and bootstrapped.

## Watchdog and recovery contract

- The watchdog is started before service shutdown and runs independently of
  the acquisition process.
- It has a fixed deadline no later than five seconds after confirmed service
  stop.
- It restores the exact service job if the main process exits, crashes, or
  fails to signal completion.
- The main process requests early restoration immediately after the two
  interface-open attempts finish.
- Restoration is idempotent: the main process and watchdog must not create
  duplicate jobs or race to bootstrap an already-running service.
- Failure to restore the service is a hard failure, prominently reported.
- The watchdog must not persist after the experiment.
- No stored administrator password, password in a script, or permanent
  passwordless sudo rule is permitted.

A watchdog cannot be considered reliable until its launchd interaction and
failure paths have been tested offline. A shell trap alone is insufficient.

## USB acquisition contract

- Run USB acquisition as the logged-in user, not as root.
- Use only ordinary `USBInterfaceOpen`; never use a seize API or equivalent.
- First attempt interfaces 2 and 4, retaining successful handles across
  service restoration.
- No interface 5 in this first test; no interface 1 or 6.
- No device-level open, control transfer, firmware handshake, vendor request,
  configuration change, alternate-setting change, endpoint transfer, reset,
  re-enumeration, capture, or playback.
- If either interface cannot be acquired, record the IOReturn and restore
  `usbaudiod` immediately. Do not retry within the same window.
- The acquisition process must remain alive to retain the open handles until
  service recovery has been checked or the user ends the test.

## Outcome classification

| Outcome | Interpretation |
| --- | --- |
| Interfaces 2 and 4 acquired and remain held after service restart | Handover success |
| Both acquired but Apple service takes them back | Partial success |
| Only one acquired | Partial acquisition |
| Neither acquired | Handover failed |
| Apple service cannot be restored | Recovery failure; stop all further tests |

A new `usbaudiod` PID is not sufficient evidence of successful service
recovery. Confirm the launchd job is loaded and the service process is present.
A new PID also does not prove that CoreAudio has recovered.

## Current status

- The earlier SIGTERM-only experiment restarted `usbaudiod` from PID 5543 to
  PID 15262.
- The after-snapshot showed PID 15262 owning interfaces 1 through 5.
- The 500 ms ownership polling log did not capture an unowned interval. This
  does not rule out a shorter interval.
- No interface acquisition was attempted in that experiment.
- The exact launchd job identity has not yet been established.
- No stop/start or interface-acquisition implementation is authorised to run
  until the read-only discovery output has been reviewed and the later
  hardware operation has been explicitly confirmed.

## Next action

Run the read-only discovery script on the M1 Pro, review the matching
`launchctl list` and domain output, then implement the service-control stage
against the verified job identity. The hardware claim test remains a separate,
explicitly confirmed operation.
