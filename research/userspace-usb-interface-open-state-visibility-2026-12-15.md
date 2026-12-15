# User-space visibility of USB interface open state — 15 December 2026

## Finding

The fact that an IORegistry interface service is attached to or matched by `usbaudiod` does not prove that the service currently has an open USB interface session. Conversely, the ordinary IORegistry properties collected so far do not expose a supported, definitive user-space query for the provider's exclusive-open state.

The kernel's `IOService` class has an `isOpen()` method, and the IOUSBFamily implementation overrides the relevant open-state handling. These are kernel-side C++ methods on the service object. Apple's user-space IOKitLib exposes functions such as `IOServiceOpen` to create a user-client connection, but does not expose a general `IOServiceIsOpen(io_service_t)` function. Creating a user-client connection is not a read-only query of another client's open state.

References:
- Apple kernel `IOService::isOpen` declaration and documentation: https://github.com/apple/darwin-xnu/blob/main/iokit/IOKit/IOService.h
- Apple user-space `IOServiceOpen` documentation: https://developer.apple.com/documentation/iokit/1514515-ioserviceopen
- User-space IOKitLib declarations: https://github.com/opensource-apple/IOKitUser/blob/master/IOKitLib.h
- IOUSBFamily's kernel-side `handleIsOpen`: https://github.com/opensource-apple/IOUSBFamily/blob/master/IOUSBFamily/Classes/IOUSBInterface.cpp

## Do not confuse busy state with open state

IOKitLib includes busy-state APIs, but service busy state is not a supported substitute for the provider's open-client state. A busy count must not be interpreted as proof that `usbaudiod` has an exclusive interface session, nor should a zero busy count be interpreted as proof that an interface is available.

## Why ordinary open is still the correct feasibility gate

The IOUSBFamily user-client implementation shows that `USBInterfaceOpen` maps to `open(false)`. In the provider open call, the implementation still adds `kUSBOptionBitOpenExclusivelyMask`; the false argument merely omits `kIOServiceSeize`. Thus ordinary user-space open requests exclusive access but does not ask the system to force another client closed.

Source:
https://github.com/opensource-apple/IOUSBFamily/blob/master/IOUSBUserClient/Classes/IOUSBInterfaceUserClient.cpp

This gives the project a clean decision boundary:

- If ordinary open returns success, immediately close and record the result. Do not issue a request, change an alternate setting, or configure an endpoint during this test.
- If it returns `kIOReturnExclusiveAccess`, stop. Do not retry with seize, terminate `usbaudiod`, reset the device, or re-enumerate it.
- Treat other errors as inconclusive or a hard stop, not permission to try a more forceful method.

## Mbox 2 application implications

The existing diagnostic wrapper calls `USBInterfaceOpen`, so it uses the ordinary exclusive-open path. The existing multi-interface diagnostic routine is not suitable as the first test because it may retain successful handles while reporting other failures. When the user explicitly approves a future test on the Mac, implement/use a separate one-interface probe with guaranteed close/release on every path.

The first required standard-default interface is 2 (playback); interfaces 4 and 5 are the two capture services. Test one interface at a time and stop at the first exclusive-access conflict. Do not automatically continue to the remaining interfaces after a conflict.

## Evidence boundary

- No new USB operation was performed for this note.
- No live interface-open state was queried.
- No claim is made that `usbaudiod` currently holds an exclusive session.
- The result is a static API/source finding, not a modern-macOS runtime test.
