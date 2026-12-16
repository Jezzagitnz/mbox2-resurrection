# IOUSBHost asynchronous isochronous I/O — user-space API review

**Research date:** 17 December 2026  
**Scope:** Check whether the Mbox 2 user-space engine must use legacy IOUSBLib for audio isochronous transfers. Static Apple API documentation review only; no hardware or transfer was accessed.

## Executive finding

A significant API option was missing from the current comparison: Apple's **IOUSBHost framework supports asynchronous isochronous transfers from an app-process user-space driver**. The project does not have to assume that Matt's legacy IOUSBLib implementation is the only user-space way to submit audio isochronous I/O.

Apple documents IOUSBHostPipe as supporting asynchronous isochronous requests through enqueueIORequest, with a frame list, frame count, first USB frame number and completion handler. The API is available on macOS 10.15 and later. The project already uses IOUSBHostInterface for the previously established interface-6 read-only work.

This does **not** solve the Mbox ownership conflict. IOUSBHostObject initialization establishes exclusive ownership of the selected IOUSBHostDevice/IOUSBHostInterface service; Apple documents that initialization fails if that service is already open for exclusive access. It therefore cannot open interfaces 2/4/5 while usbaudiod owns them. The normal no-capture/no-seize path remains the only permitted path.

## Apple API evidence

- IOUSBHost framework overview: describes host-mode user-space USB drivers and lists IOUSBHostInterface and IOUSBHostPipe as function-driver APIs.
- IOUSBHostPipe: explicitly supports control, bulk, interrupt and isochronous I/O. Its asynchronous isochronous API is enqueueIORequest(with:frameList:frameListCount:firstFrameNumber:completionHandler:).
- IOUSBHostIsochronousCompletionHandler: asynchronous completion receives an IOReturn status and the frame list.
- IOUSBHostInterface: can select an alternate setting and create endpoint pipes.
- IOUSBHostObject initialization: default options are IOUSBHostObjectInitOptionsNone; it creates a kernel communication channel and establishes exclusive ownership. If the underlying device/interface is already open for exclusive access, initialization returns nil.
- IOUSBHostObjectInitOptionsDeviceCapture terminates all device and interface clients and causes a reset on destroy. DeviceSeize is also a separate option. Both are excluded.

Apple references:
- https://developer.apple.com/documentation/iousbhost/
- https://developer.apple.com/documentation/iousbhost/iousbhostpipe
- https://developer.apple.com/documentation/iousbhost/iousbhostinterface
- https://developer.apple.com/documentation/iousbhost/iousbhostobject/initwithioservice:options:queue:error:interesthandler:
- https://developer.apple.com/documentation/iousbhost/iousbhostobjectinitoptions

## Implications for Mbox 2

1. Do not assume the audio engine must be built around deprecated IOUSBLib solely because Matt's Eleven Rack engine uses it. IOUSBHostPipe is a documented modern app-process option for asynchronous isochronous I/O.
2. Keep the API choice open until a small, isolated compile/API prototype confirms the required macOS SDK surface and callback/frame-list behaviour.
3. If interface 2, 4 or 5 is owned by usbaudiod, do not initialize IOUSBHostInterface for that service. The documented exclusive-open behaviour makes the outcome predictable; do not test by repeatedly opening an owned interface.
4. If a fresh read-only owner report shows a required interface is not owned, the next approved feasibility test should use the ordinary IOUSBHostInterface initializer with IOUSBHostObjectInitOptionsNone, then create an IOUSBHostPipe for a verified endpoint. Do not call DeviceCapture, DeviceSeize, selectAlternateSetting, or enqueue any transfer as part of an initial API/ownership probe.
5. Only after a separate approved test plan should the project attempt alternate-setting selection and a bounded isochronous transfer. The Mbox full-speed 1 ms frame cadence, feedback endpoint, packet sizing and original-driver topology must be used; do not copy Eleven Rack high-speed microframe constants.
6. Compare IOUSBHostPipe against IOUSBLib on callback scheduling, frame-number semantics, transfer queue depth, buffer lifetime, error reporting and timing stability before selecting the production transport.

## Correction to upstream comparison

Matt's 14 December reply is authoritative about his own implementation: Eleven Rack uses IOUSBLib and ordinary interface opens because Apple's class driver does not match its vendor-specific audio interfaces. His implementation choice is not evidence that IOUSBHostPipe lacks asynchronous isochronous support. The Mbox project should cite the Apple IOUSBHost API directly and validate it on the target Mac rather than inherit a claim that IOUSBLib is the only app-process isochronous API.

## Current decision

- Modern app-process isochronous API candidate: **IOUSBHostPipe asynchronous enqueue API**.
- Legacy IOUSBLib: still a valid comparison/reference, not automatically the default.
- Access to interfaces 2/4/5 while usbaudiod owns them: **blocked by exclusive ownership**.
- No ownership bypass, seizure, capture, service eviction, reset, or security change is acceptable.
- No hardware test or USB transfer was performed for this note.
