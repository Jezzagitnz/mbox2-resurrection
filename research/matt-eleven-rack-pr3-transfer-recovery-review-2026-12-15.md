# Matt Housley Eleven Rack PR #3 — Transfer Recovery Review for Mbox 2

**Date reviewed:** 2026-12-15  
**Reference:** https://github.com/Matt-Housley/eleven-rack-driver/pull/3  
**Status:** Static review of the open PR diff only. Matt states the changes have not yet been built on macOS or tested on hardware.

## Purpose

Extract reusable USB isochronous-transfer lifecycle lessons without importing Eleven Rack-specific hardware control, recovery, or scheduling assumptions into the Mbox 2 implementation.

## What PR #3 changes

The PR addresses an Eleven Rack engine failure loop in which an isochronous completion error stopped the process, the app relaunched it, and the unchanged device immediately failed again. The PR describes several contributing problems: a late request could remain unschedulable after the engine missed its request window; failed playback submissions could silently lose requests from the pool; and teardown could leave transfers outstanding.

The proposed changes include:

- Track outstanding requests across both capture and playback.
- Inspect per-frame status separately from the overall request completion status; skip bad frames while preserving good frames in the same request.
- Treat transient request errors as recoverable rather than immediately exiting.
- On a late-scheduling result (kIOReturnIsoTooOld), query the bus frame and retry from a future frame.
- Treat failed submissions as explicit errors rather than silently losing a request.
- Abort and drain outstanding requests before changing alternate settings or closing interfaces.
- Use bounded in-process recovery after sustained capture errors or a capture-progress stall.
- Add watchdogs for transfers that do not drain and for capture that stops advancing.
- Add counters for frame errors, request errors, playback errors, resynchronisations and recoveries.
- Keep diagnostics out of the real-time audio callback path; throttle ring attachment and remove callback-path logging in the HAL changes.
- Add a time-constraint policy for the Eleven Rack USB thread.

## Mbox 2 lessons worth carrying forward

These are design requirements to consider when implementing Mbox streaming, not code to copy blindly:

1. **Request ownership must be explicit.** Every submitted request remains accounted for until its completion callback has run or a documented cancellation path has completed.
2. **Teardown must drain.** Stop re-arming first, abort outstanding requests, process completions, then leave the streaming alternate setting and close interfaces. Do not free request buffers while the USB stack may still reference them.
3. **Inspect frame-level results.** A successful overall completion does not imply every isochronous frame succeeded. Preserve valid frames and record invalid ones independently.
4. **Never silently drop a request.** Every failed submit must have a deliberate bounded response and must not leak a request slot or permanently shrink the pool.
5. **Separate transient faults from loss of progress.** Count errors and measure actual capture progress; do not restart on every isolated bad frame.
6. **Bound all recovery.** Recovery must have explicit limits and observable failure states. A tight process restart loop is not recovery.
7. **Keep real-time paths small.** No blocking ring attachment, file I/O, or routine logging in Core Audio I/O callbacks.
8. **Make timing a device-specific layer.** Keep frame-number scheduling and request geometry behind an Mbox-specific scheduler so the transport cadence can be independently verified.

## Do not port these PR #3 behaviours to Mbox 2

- USBDeviceOpenSeize or any seize fallback. Mbox 2 must use ordinary opens only and stop if access is denied.
- USBDeviceReEnumerate, port reset, or any automatic/manual device reset path in the initial implementation.
- The Eleven Rack recovery sequence (abort, alternate setting 0, re-assert its clock and rate, alternate setting 1).
- Eleven Rack clock-source controls, rate controls, endpoint assumptions, or stream format.
- High-speed USB microframe timing, 125-microsecond scheduling assumptions, or the PR's scheduling constants.
- The PR's real-time scheduling policy without a separate Mbox-specific analysis and explicit decision.

The Mbox 2 is USB 1.1 full-speed: bus frames are 1 ms, not Eleven Rack high-speed microframes. The Mbox scheduler must be derived from its own descriptors, endpoint intervals, packet sizes, and original-driver evidence.

## Mbox-specific implementation gates

Before designing request-pool sizes or frame scheduling:

1. Reconcile the actual Mbox descriptors and alternate settings for audio interfaces 2 and 4 against the original Mavericks driver's stream setup.
2. Establish that ordinary opens of those interfaces are allowed on the target macOS. If denied, stop; do not seize or force ownership.
3. Verify endpoint direction, transfer type, maximum packet size, interval and alternate-setting selection.
4. Establish the Mbox wire format and packet cadence, including packed 24-bit byte order.
5. Keep the initial engine's failure behaviour conservative: stop cleanly and report the failure; do not reset/re-enumerate the hardware.

Only after a minimal Mbox stream is proven should a bounded recovery state machine be designed. Recovery should not obscure the first cause of failure.

## Validation status

- This is a static review of PR #3's patch, not a test result.
- Matt's PR says the Swift and C++ changes are not yet built on macOS and the hardware tests are outstanding.
- No Mbox source code was changed by this review.
- No USB hardware operation was performed.
