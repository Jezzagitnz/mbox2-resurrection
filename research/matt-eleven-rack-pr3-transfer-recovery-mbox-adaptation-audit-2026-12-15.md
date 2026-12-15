# Matt Eleven Rack PR #3 — transfer-recovery adaptation audit

Status: read-only review of Matt Housley's open PR #3 at review time (2026-12-15). PR #3 was still open and its description marked the macOS build and hardware tests as not yet completed. This review is not a claim that the patch is merged, built, or hardware-validated.

Upstream:
- PR: https://github.com/Matt-Housley/eleven-rack-driver/pull/3
- Issue #1 (failure context): https://github.com/Matt-Housley/eleven-rack-driver/issues/1
- Matt's explanation of the intended normal USB-open and security model: https://github.com/Matt-Housley/eleven-rack-driver/issues/2#issuecomment-7697458821

## Transfer lifecycle concepts worth adapting

The PR addresses several genuine asynchronous-isoc lifecycle failure modes:

1. **Inspect per-frame completion status.** A request can contain both good and bad frame-list entries. Skip bad microframes and continue processing valid frames rather than discarding all useful data or terminating immediately.
2. **Treat late scheduling separately.** On `kIOReturnIsoTooOld`, resynchronise the next scheduled bus frame to the current bus frame plus a lead, then retry once. This is distinct from an ordinary transfer completion error.
3. **Never silently lose a request.** A failed playback submit must be counted and handled; otherwise a request can disappear from the pool and playback gradually starves.
4. **Track in-flight ownership.** Abort/drain requests before changing alternate settings, reusing request buffers, or tearing down interfaces. Do not free buffers while callbacks can still refer to them.
5. **Use sustained-failure thresholds and a watchdog.** Distinguish an isolated bad microframe from a stream that has stopped making progress. Bound the drain period and fail safely if callbacks never return.
6. **Keep recovery on the engine control/run-loop path.** Completion callbacks may update bounded counters and trigger a state transition, but a full stop/reconfigure/re-arm must not race with an in-progress arm loop.
7. **Make thread scheduling a measured option.** PR #3 adds a time-constraint scheduling attempt for the USB thread. This is a tuning variable to evaluate, not a guaranteed fix or a priority setting to copy blindly.

## Mbox-specific constraints

- Mbox is USB 1.1 full-speed. Eleven Rack's 125-microsecond high-speed microframe schedule, 16 frame-list entries per request, request sizes, 32-request pool, and 25-frame scheduling lead are not transferable constants.
- Mbox transfer frame-list cadence, maximum packet sizes, endpoint synchronization behaviour, and exact scheduling lead must come from the actual descriptors and original Mbox driver evidence.
- Mbox's capture/playback endpoint topology is not fully resolved by the Linux quirk alone. Do not instantiate an isoch scheduler until the original driver stream tables and factory callsites are reconciled.
- Transfer callbacks must carry/validate a generation so a completion from an earlier stream incarnation cannot publish into a restarted ring.
- Track in-flight counts and request ownership separately by direction even if the initial implementation happens to use one serialized run loop.
- Keep all transfer buffers allocated before scheduling. No allocation, logging, or blocking IPC in the HAL I/O callback.
- The engine remains the only owner of ordinary USB handles. No interface seizure or forced ownership.

## Explicitly excluded from Mbox

PR #3 also includes recovery actions that are outside the Mbox project's agreed safety model:

- `USBDeviceReEnumerate` / USB port reset;
- automatic escalation to a device reset after repeated in-process recoveries;
- an automatic reset-on-relaunch path;
- UI wording/actions that turn a normal engine restart into a hardware reset.

Do not port these actions. A stream fault must stop new scheduling, drain what can be drained, preserve diagnostics, and report a fault. No automatic USB reset, re-enumeration, interface seizure, or forced capture.

Also do not copy the Eleven Rack recovery sequence of clock-source reassertion and alternate-setting transitions until the Mbox original-driver analysis establishes the exact Mbox sequence and the user explicitly authorises hardware-changing tests. Those actions may eventually be part of a controlled, user-approved Mbox recovery design, but they are not safe generic fallbacks.

## Validation status and next gates

PR #3's own description records that its C engine syntax check passed against stand-in headers, while the macOS build and hardware tests were still unchecked at the time reviewed. Treat its design as useful but provisional.

Mbox gates:
1. Decode the Mbox original-driver stream table and interface factory selectors; resolve which services are actually active.
2. Confirm descriptors and endpoint properties from the user's real Mbox capture.
3. Derive full-speed request cadence and frame-list sizing from evidence, not Eleven Rack constants.
4. Implement a small request-pool state machine with explicit request ownership, in-flight accounting, generation tagging, per-frame status handling and bounded drain.
5. Unit-test synthetic completion patterns: mixed good/bad frames, empty request, late submit, failed submit, abort during stop, duplicate/late callback, and callback from stale generation.
6. Only then test on the M1 Pro and physical Mbox, with hardware-changing commands individually reviewed and explicitly approved.

No Mbox USB operations were performed. No Matt source was copied. No automatic reset/re-enumeration has been introduced.
