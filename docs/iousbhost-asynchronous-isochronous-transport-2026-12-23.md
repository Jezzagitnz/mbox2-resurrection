# IOUSBHost asynchronous isochronous transport boundary — 23 December 2026

## Implemented

`Mbox2IOUSBHostInterfaceSession` now provides the explicit modern interface-session boundary. It creates an ordinary `IOUSBHostInterface` object with neutral options (no device capture or seize), retains it for the session, requires explicit alternate-setting selection before copying a pipe, and destroys the interface session on close/deinitialisation. Selecting an alternate setting invalidates prior pipes, as Apple documents. The class is not instantiated automatically; creating it attempts exclusive ordinary ownership and must only happen after a user-initiated start or approved diagnostic.

`Mbox2IOUSBHostIsochronousTransport.swift` adds a narrow wrapper around Apple's current `IOUSBHostPipe.enqueueIORequest(with:transactionList:transactionListCount:firstFrameNumber:options:completionHandler:)` API. `Mbox2USBControllerClockSample` retains the raw microframe number, converted USB frame number, and associated `IOUSBHostTime` for future clock-anchor integration.

The wrapper:

- Accepts an already-created `IOUSBHostPipe` plus its associated `IOUSBHostObject` frame-clock source (normally the `Mbox2IOUSBHostInterfaceSession` interface object); the transport itself does not discover, create, open, or seize an interface.
- Accepts an explicit per-frame byte-count list and a caller-supplied first USB frame number.
- Reads the USB controller's current microframe and associated host absolute time from the associated `IOUSBHostObject` using Apple's Objective-C `currentMicroframeWithTime:error:` method. The current Xcode 27 Swift importer does not expose this selector as a callable member on `IOUSBHostObject`, despite the public Objective-C API documentation. A small synchronous Objective-C bridge in `Mbox2USBPluginBridge.m` calls the documented selector and returns the microframe, host time and IOReturn status to Swift. This keeps the transport on the documented IOUSBHost API rather than guessing an alternate clock source. The bridge takes a borrowed reference only for the duration of the call; it does not acquire, open or retain a USB object. The controller microframe counter advances in 125-microsecond units; the frame index used by `IOUSBHostPipe.firstFrameNumber` omits the three low microframe bits, so the conversion is `microframe / 8`. The pure scheduler now owns this conversion and tests the boundaries (0, 7, 8, 15, 16) plus a large counter value. This is a controller-clock conversion, not a claim that a full-speed device itself transmits USB 2.0 microframes. The Mbox 2's wire cadence remains full-speed 1-ms frames, and the mapping still needs confirmation against a live controller clock on the target Mac. `Mbox2USBControllerClockSample.frameBoundaryHostTime` now adjusts the returned host time back to the start of the containing 1-ms USB frame by subtracting the within-frame microframe offset (converted to Mach absolute-time ticks using `mach_timebase_info`). This provides a frame-aligned host-time candidate. `hardwareClockAnchor(sampleTime:atUSBFrameNumber:)` now projects the host time for the scheduled first USB frame and associates it with the engine's known absolute sample cursor. The scheduler can advance that anchor by one full-speed USB frame using the expected sample-frame count for that frame. It deliberately advances by requested/expected sample frames, not transferred bytes, so short packets do not compress the sample timeline. Apple defines each isochronous transaction's `timeStamp` as its observed completion time; interrupt latency and system load can cause several transactions to share one timestamp. Those callback timestamps are retained for diagnostics but are not treated as frame-boundary clock anchors. The live engine still needs to maintain the shared absolute sample cursor and publish each coherent sample/host-time pair into ABI v2.
- Reproduces the original driver's coordinated start target: current frame + 2, rounded upward to a four-frame boundary for the asynchronous path.
- Advances subsequent AdaptiveRead lists by two frames and AsyncWrite lists by four frames. These scheduling calculations are separately unit-tested.
- Requires an explicit non-zero frame number rather than relying on the XHCI-only "next available frame" behavior.
- Retains the mutable transfer buffer and transaction-list allocation until the asynchronous completion callback arrives.
- Copies per-frame requested length, completed length, status and observed completion timestamp before returning from the IOUSBHost callback.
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
- https://developer.apple.com/documentation/iousbhost/iousbhostobject\n- https://developer.apple.com/documentation/iousbhost/iousbhostobject/currentmicroframewithtime:error:\n- https://developer.apple.com/documentation/iousbhost/iousbhostobject/framenumberwithtime:
- https://developer.apple.com/documentation/iousbhost/iousbhostisochronouscompletionhandler
- https://developer.apple.com/documentation/iousbhost/iousbhostisochronousframe/requestcount
- https://developer.apple.com/documentation/iousbhost/iousbhostisochronousframe/completecount

## Validation boundary

The app's macOS CI build and the standalone interface-control compile check the Swift caller, Objective-C selector and bridging-header declaration together. No Mbox was opened, no endpoint transfer was enqueued, no alternate setting was changed, and no hardware test was performed while adding it.
