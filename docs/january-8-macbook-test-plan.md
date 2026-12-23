# January 8 MacBook test plan

Date prepared: 2026-12-23

## Objective

Use the first available MacBook session to determine whether ordinary, cooperative interface ownership can release Mbox 2 streaming interfaces 2, 4 and 5, then establish whether the existing asynchronous transport can open the real endpoint pipes. Preserve the current macOS USB audio state whenever possible.

Do not run the entire sequence automatically. Capture each result before deciding whether to proceed.

## Test order

### 0. Read-only baseline

1. Connect the standard Digidesign Mbox 2 (VID 0x0DBA, PID 0x3000).
2. Run the app's read-only device-presence check.
3. Record the IORegistry interface children, current Core Audio device/stream appearance, sample rate, and LED state.
4. Do not change configuration or open audio interfaces during this baseline.

### 1. Cooperative ordinary-open test — first ownership priority

1. Run **Cooperative ordinary-open request** once.
2. The app registers a general-interest observer, attempts ordinary `IOUSBHostInterface` open with options none, and waits for a service `WasClosed` notification.
3. It retries exactly once only if that notification arrives.
4. It stops at the first interface that remains unavailable.

Interpretation:
- Immediate open succeeds: the interface was already available at the time of the test.
- Open succeeds after a WasClosed event: strong evidence of a cooperative release; record the event and retry result.
- AttemptingOpen observed but no WasClosed: the notification broadcast occurred, but no service close was observed within the wait.
- No AttemptingOpen observed: the expected open-notification path was not observed; do not escalate.

Do not run another app's audio workload during this short test. If macOS voluntarily releases an idle interface, its USB audio device may briefly disappear.

### 2. Interface-6 one-shot request — separate firmware observation

Only if needed, initialise interface 6 through ordinary access and send the original one-byte request once (0xC0/0x85, wValue=1, wIndex=1, length=1). Record the exact response and LED/device appearance. A response of 0x01 means retry/loading, not ready. Do not poll.

### 3. No-match configuration handoff — only if ordinary access fails

This is the more disruptive fallback experiment. Explicitly confirm it in the app.

- The app closes its own USB handles.
- It opens the parent device ordinarily (options none).
- It requests configuration 1 with `matchInterfaces=false`.
- It records the before/after child-interface registry snapshot.
- Do not assume that a missing interface child means ownership is solved until services have settled and a fresh snapshot is taken.

### 4. Post-handoff ordinary open/close test

Only after a successful no-match handoff, test interfaces 2, 4 and 5 using:
- modern `IOUSBHostInterface` open/destroy;
- legacy IOUSBLib ordinary `USBInterfaceOpen`/close.

No pipes, alternate settings, endpoint transfers or streaming are part of this test.

### 5. Restore normal macOS matching

Use the app's separate restore action to request configuration 1 with normal interface matching. Confirm whether the Mbox reappears in Core Audio and whether the expected interface services return.

## Stop conditions

Stop immediately and preserve the diagnostic report if:
- a service notification indicates removal/termination rather than a normal close;
- an open or close call fails in a way that leaves ownership uncertain;
- the device disappears or fails to return after a configuration transition;
- the app reports a failed restoration.

Do not use seize, capture, forced termination of `usbaudiod`, launchd bootout, SIP changes, device reset, or firmware/EEPROM writes during this session.

## Evidence to save

For each test, save:
- the app's full diagnostic report;
- interface number and API path;
- initial open result;
- whether `kIOMessageServiceIsAttemptingOpen` was observed;
- whether `kIOMessageServiceWasClosed` was observed;
- whether a single retry was attempted and its result;
- Core Audio device/stream state before and after;
- LED state before and after.

The current cooperative diagnostic destroys a successful test handle immediately. Therefore, a successful result proves only that an ordinary open was possible at that moment; it does not yet prove the engine can retain ownership against a later usbaudiod retry. If it succeeds, the next experiment should be a separate, short, explicitly confirmed retention check that holds the ordinary handle briefly and observes whether another attempting-open notification arrives. Do not treat temporary success as sustained ownership.\n\nThe highest-value outcome is an ordinary open succeeding after an observed WasClosed event. That would validate a cooperative release path without seize/capture. If it does not happen, the next decision should be based on the recorded notification evidence rather than an automatic escalation.
