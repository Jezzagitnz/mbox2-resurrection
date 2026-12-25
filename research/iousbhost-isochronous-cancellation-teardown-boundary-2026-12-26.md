# IOUSBHost isochronous cancellation and teardown boundary

Date: 2026-12-26

## Scope

This note records the documented API boundary for stopping the current
`Mbox2IOUSBHostIsochronousTransport`. It does not authorize a hardware test,
interface open, firmware operation, or a change to the project's ownership
constraints.

## Verified Apple API facts

1. `IOUSBHostPipe.abortWithOption:error:` aborts pending input/output requests.
   Apple documents that the synchronous option blocks new requests while the
   abort is in progress. The API is available on macOS 10.15 and later.
   Reference:
   https://developer.apple.com/documentation/iousbhost/iousbhostpipe/abortwithoption%3Aerror%3A

2. `IOUSBHostPipe.abortWithError:` aborts pending I/O synchronously and blocks
   new requests. Reference:
   https://developer.apple.com/documentation/iousbhost/iousbhostpipe/abortwitherror%3A

3. The isochronous enqueue API accepts a completion handler that receives the
   transfer status and completed transaction list. Apple's public documentation
   describes the completion handler's parameters, but the material reviewed
   here does not explicitly guarantee whether an abort invokes that handler
   exactly once for every queued isochronous request, nor does it define the
   lifetime of the transaction-list pointer in every abort/device-removal
   interleaving.
   Reference:
   https://developer.apple.com/documentation/iousbhost/iousbhostpipe

4. The general asynchronous I/O enqueue documentation says the completion
   handler runs after a request completes or times out, and does not run when
   enqueue itself returns an error. That statement is useful for enqueue
   failure handling, but it is not an explicit isochronous-abort guarantee.
   Reference:
   https://developer.apple.com/documentation/iousbhost/iousbhostpipe/enqueuecontrolrequest%3Adata%3Acompletiontimeout%3Aerror%3Acompletionhandler%3A

## Current implementation assessment

The transport currently:

- retains each `NSMutableData` buffer and allocated transaction list in a
  pending-request dictionary before submitting the request;
- removes and frees the request's transaction list in the completion path;
- removes and frees the pending allocation if enqueue throws;
- copies transaction metadata in the IOUSBHost completion callback, then
  dispatches payload copying and the client callback to a non-real-time queue;
- has a `stopAcceptingRequests()` gate which prevents requests not yet admitted
  from being accepted.

This is a useful admission-control step, not a complete stop or teardown
protocol. A request admitted before the gate closes may still be between
registration and submission when `stopAcceptingRequests()` returns. Already
submitted requests remain pending until their terminal path is established.
The owner must retain the pipe and interface session while requests may still
reference them.

## Required design before adding abort

Do not assume that synchronous abort implies the Swift completion closure
runs synchronously, or that every completion callback is delivered exactly
once. Before implementing abort or device-removal teardown, establish the
following from an Apple-confirmed contract or a controlled test on a disposable
test interface/device:

1. Whether abort causes the isochronous completion handler to run for every
   accepted request, and with which status.
2. Whether callbacks may run inline/re-entrantly during abort.
3. Whether abort can return before callbacks finish when using an asynchronous
   abort option.
4. Whether device removal follows the same callback and memory-lifetime rules.
5. Whether a callback can be racing with enqueue failure or owner shutdown.

The implementation should then use a single exactly-once terminalization path
for each request (normal completion, enqueue failure, abort, or removal),
protect pending-state transitions under the existing lock, and ensure the
transaction list and data buffer are freed only after IOUSBHost no longer owns
or references them. Avoid waiting for callbacks while holding the lock they
need to acquire.

## Current decision

Keep `stopAcceptingRequests()` as admission control only. Do not add a call to
`abortWithOption:error:` yet, and do not destroy the pipe/interface session
while the pending-request set is non-empty. This deliberately leaves unplug and
full shutdown marked incomplete rather than risking use-after-free or leaked
request state.

No hardware was accessed for this review.
