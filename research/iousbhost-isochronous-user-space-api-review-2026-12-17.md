# IOUSBHost asynchronous isochronous I/O — user-space API review

**Research date:** 17 December 2026  
**Scope:** Compare the app-process IOUSBHost isochronous APIs and the Mbox 2 ownership boundary. Static Apple documentation review only; no hardware or transfer was accessed.

## Executive finding

Apple's **IOUSBHost framework supports asynchronous isochronous transfers from an app-process user-space driver**. It exposes two API shapes:

1. **Per-frame-list API** — IOUSBHostIsochronousFrame with enqueueIORequestWithData:frameList:frameListCount:firstFrameNumber:error:completionHandler:. Apple documents availability from macOS 10.15 through macOS 27.0. Each frame records requested bytes, completed bytes, status and completion timestamp.
2. **Transaction-list API** — IOUSBHostIsochronousTransaction with enqueueIORequestWithData:transactionList:transactionListCount:firstFrameNumber:options:error:completionHandler:. The method is documented from macOS 12.0. Each transaction records status, requested/completed counts, buffer offset and timestamp; transaction options include wrap.

The Mbox project should compile-check both against the current SDK. Do not assume the newer transaction-list method is automatically better for this USB 1.1 full-speed device. The per-frame API's one-frame-per-record model may map more naturally to the Mbox's 1 ms full-speed cadence. Compare actual semantics, endpoint packet layout and scheduling before choosing.

## Ownership boundary

This does **not** solve the Mbox ownership conflict. IOUSBHostObject initialization establishes exclusive ownership of the selected IOUSBHostDevice/IOUSBHostInterface service; Apple documents that initialization fails if that service is already open for exclusive access. It therefore cannot open interfaces 2/4/5 while usbaudiod owns them.

The normal no-capture/no-seize path remains the only permitted path. DeviceCapture terminates existing drivers; DeviceSeize is also excluded. Do not initialize interfaces 2/4/5 if the read-only owner report identifies usbaudiod.

## API details relevant to Mbox

- IOUSBHost framework: app-process host-mode USB driver API, available on macOS.
- IOUSBHostInterface creates endpoint pipes using copyPipeWithAddress: and exposes selectAlternateSetting:.
- selectAlternateSetting: sends the USB SET_INTERFACE request, aborts pending I/O and invalidates existing pipes. It is state-changing and must not be part of an initial API or ownership probe.
- Both asynchronous isochronous APIs accept a first USB frame number. The frame-list API documents querying the current frame with frameNumberWithTime:; frame number zero means next available frame only on XHCI. Do not assume frame 0 has portable semantics.
- The frame-list API exposes per-frame requestCount, completeCount, status and timeStamp.
- The transaction-list API exposes per-transaction status, requestCount, offset, completeCount, timeStamp and options.
- The completion handler is called when a successfully queued request completes or times out; it is not called if the enqueue method itself returns an error.
- Pipe abort APIs exist, including synchronous abort that blocks new requests. Shutdown/abort ordering and buffer lifetime need explicit design before implementation.

## Mbox-specific implications

1. Do not assume the audio engine must use deprecated IOUSBLib solely because Matt's Eleven Rack engine uses it. IOUSBHostPipe is a documented modern app-process isochronous option.
2. Keep both IOUSBHost shapes in the API comparison. The frame-list API is the conservative compatibility baseline; transaction-list is a newer alternative to evaluate.
3. If interface 2, 4 or 5 is owned by usbaudiod, do not initialize IOUSBHostInterface for that service. The exclusive-open behaviour is documented.
4. If a fresh read-only owner report shows a required interface is not owned, an initial feasibility probe may use IOUSBHostObjectInitOptionsNone and create a pipe for a verified endpoint. Do not select alternate settings or enqueue transfers during that first probe.
5. Only after separate approval should the project attempt alternate-setting selection and bounded isochronous I/O. Use the Mbox full-speed 1 ms frame cadence, endpoint-specific packet sizing, feedback endpoint topology and original-driver mode. Do not copy Eleven Rack high-speed microframe assumptions.
6. Compare IOUSBHost and IOUSBLib on callback scheduling, frame-number semantics, queue depth, buffer lifetime, error reporting and timing stability.

## Core Audio alternative remains first

Before implementing a custom USB audio transport, test whether Apple's USB Audio class driver exposes usable physical Mbox input/output streams through Core Audio. If it works, use the physical device directly first. The virtual HAL/helper bridge remains conditional and should not be built before a physical IOProc succeeds.

## Compile-only check added

tools/mbox2-iousbhost-isoch-api-smoke.mm now references both Objective-C selectors. The functions are never called and do not create IOUSBHost objects, pipes or USB transfers. The hardware candidate build compiles this source on macOS 26 CI. A successful compile validates SDK declarations only, not ownership or transfer behaviour.

## Current decision

- Preferred first architecture test: native Apple USB Audio device through Core Audio.
- Direct USB transport candidate if ordinary interface ownership is available: compare IOUSBHost per-frame and transaction-list APIs against IOUSBLib.
- Interfaces 2/4/5 while usbaudiod owns them: blocked under the project's constraints.
- No ownership bypass, seizure, capture, service eviction, reset, or security change.
- No hardware test or USB transfer was performed for this note.

## Apple references

- https://developer.apple.com/documentation/iousbhost/
- https://developer.apple.com/documentation/iousbhost/iousbhostpipe
- https://developer.apple.com/documentation/iousbhost/iousbhostpipe/enqueueiorequest(with:framelist:framelistcount:firstframenumber:completionhandler:)
- https://developer.apple.com/documentation/iousbhost/iousbhostpipe/enqueueiorequest(with:transactionlist:transactionlistcount:firstframenumber:options:completionhandler:)
- https://developer.apple.com/documentation/iousbhost/iousbhostisochronousframe
- https://developer.apple.com/documentation/iousbhost/iousbhostisochronoustransaction
- https://developer.apple.com/documentation/iousbhost/iousbhostobject/initwithioservice:options:queue:error:interesthandler:
