# IOUSBHost asynchronous isochronous transport boundary — 23 December 2026

## Implemented

`Mbox2IOUSBHostInterfaceSession` now provides the explicit modern interface-session boundary. It creates an ordinary `IOUSBHostInterface` object with neutral options (no device capture or seize), retains it for the session, requires explicit alternate-setting selection before copying a pipe, and destroys the interface session on close/deinitialisation. Selecting an alternate setting invalidates prior pipes, as Apple documents. The class is not instantiated automatically; creating it attempts exclusive ordinary ownership and must only happen after a user-initiated start or approved diagnostic.

`Mbox2IOUSBHostIsochronousTransport.swift` adds a narrow wrapper around Apple's current `IOUSBHostPipe.enqueueIORequest(with:transactionList:transactionListCount:firstFrameNumber:options:completionHandler:)` API.

The wrapper:

- Accepts an already-created `IOUSBHostPipe` plus its associated `IOUSBHostObject` frame-clock source (normally the `Mbox2IOUSBHostInterfaceSession` interface object); the transport itself does not discover, create, open, or seize an interface.
- Accepts an explicit per-frame byte-count list and a caller-supplied first USB frame number.
- Reads the USB controller frame counter from the associated `IOUSBHostObject` using `frameNumberWithTime:`. The pipe itself does not expose this method; the first implementation incorrectly tried to call it on `IOUSBHostPipe` and was corrected after the macOS CI compiler caught it.
- Reproduces the original driver's coordinated start target: current frame + 2, rounded upward to a four-frame boundary for the asynchronous path.
- Advances subsequent AdaptiveRead lists by two frames and AsyncWrite lists by four frames. These scheduling calculations are separately unit-tested.
- Requires an explicit non-zero frame number rather than relying on the XHCI-only "next available frame" behavior.
- Retains the mutable transfer buffer and transaction-list allocation until the asynchronous completion callback arrives.
- Copies per-frame requested length, completed length, and status before returning from the IOUSBHost callback.
- Dispatches payload copying and the client completion callback to a non-real-time serial queue.
- Rejects malformed plans, mismatched playback payload sizes, oversized buffers, and exhausted request identifiers.

For the original AdaptiveRead capture path, the intended caller supplies the two decoded USB-frame lengths for each request. The wrapper is generic enough to carry another explicit frame count, but it does not invent the Mbox playback frame-list shape.

## Deliberately not implemented here

This file does not:

- Open interface 2, 4, or 5, or try to bypass an existing macOS owner.
- Perform a no-match configuration handoff.
- Select an alternate setting or create/reopen endpoint pipes.
- Choose queue depth, USB frame cadence, feedback timing, or clock drift correction.
- Feed the packed-S24 capture/playback rings or publish shared-memory audio.
- Start transfers automatically or access hardware when the app launches.

Those operations belong to separate lifecycle and scheduling layers. The next integration must first obtain an interface and pipe through an ordinary, non-forcing ownership path. If macOS reports the interface busy, the engine must stop without escalation.

## Apple API basis

Apple documents IOUSBHost as a user-space framework for custom and non-class-compliant USB devices. `IOUSBHostPipe` supports asynchronous isochronous requests with a retained mutable data buffer, a transaction-list pointer, a transaction count, a first frame number, transfer options, and a completion handler. Each completed frame reports its own status and actual byte count.

References:

- https://developer.apple.com/documentation/iousbhost/
- https://developer.apple.com/documentation/iousbhost/iousbhostpipe
- https://developer.apple.com/documentation/iousbhost/iousbhostobject
- https://developer.apple.com/documentation/iousbhost/iousbhostisochronouscompletionhandler
- https://developer.apple.com/documentation/iousbhost/iousbhostisochronousframe/requestcount
- https://developer.apple.com/documentation/iousbhost/iousbhostisochronousframe/completecount

## Validation boundary

The app's macOS CI build is the compile check for this wrapper. No Mbox was opened, no endpoint transfer was enqueued, no alternate setting was changed, and no hardware test was performed while adding it.
