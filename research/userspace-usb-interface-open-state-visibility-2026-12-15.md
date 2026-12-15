# User-space visibility of USB interface open state — 15 December 2026

## Corrected finding

A general user-space `IOService::isOpen()` call is not exposed by IOKitLib: it is a kernel-side C++ method. However, that does **not** mean the user-space process has no useful way to inspect USB interface ownership.

The `IOUSBHostInterface` registry entry can expose a `UsbExclusiveOwner` property. Matt Housley explicitly identified this property in his 14 December 2026 reply to the Mbox project and explained that it names the current open owner. The user's own Mbox 2 IORegistry capture from 19 November 2026 already showed:

- Interfaces 1, 2, 3, 4 and 5: `UsbExclusiveOwner = "pid 84971, usbaudiod"`.
- Interface 6: no `UsbExclusiveOwner` property shown.
- The user separately confirmed that interface 6 ordinary access succeeded and the interface object was immediately released.

This is stronger evidence than merely seeing `usbaudiod` attached or matched in the IORegistry. At the time of that capture, `usbaudiod` was the named exclusive owner of the three interfaces required by the standard Mbox 2 default audio configuration (2, 4 and 5).

**Date limitation:** the 19 November capture is historical. It proves the ownership state at that time, not necessarily the state of a later connection. When the Mac is next available, a fresh read of `UsbExclusiveOwner` is the first check; do not repeat it by opening interfaces if the property already names `usbaudiod`.

## Kernel API versus registry property

The kernel's `IOService` class has an `isOpen()` method, and IOUSBFamily implements kernel-side open-state handling. Apple's user-space IOKitLib exposes functions such as `IOServiceOpen` to create a user-client connection, but does not expose a general `IOServiceIsOpen(io_service_t)` function.

That distinction does not invalidate the `UsbExclusiveOwner` registry property. A read-only registry-property lookup is different from calling the kernel method directly and does not open or claim the interface.

References:
- Matt Housley's reply identifying `UsbExclusiveOwner`: https://github.com/Matt-Housley/eleven-rack-driver/issues/2#issuecomment-7697458821
- Apple kernel `IOService::isOpen` declaration: https://github.com/apple/darwin-xnu/blob/main/iokit/IOKit/IOService.h
- Apple user-space `IOServiceOpen` documentation: https://developer.apple.com/documentation/iokit/1514515-ioserviceopen
- User-space IOKitLib declarations: https://github.com/opensource-apple/IOKitUser/blob/master/IOKitLib.h

## Do not confuse busy state with open state

IOKitLib includes busy-state APIs, but service busy state is not a substitute for the provider's open-client state. Do not infer exclusive ownership from a busy count. Prefer the `UsbExclusiveOwner` property when present.

## Ordinary open remains non-seizing but exclusive

The IOUSBFamily user-client implementation shows that ordinary `USBInterfaceOpen` maps to `open(false)`. In the provider open call, the implementation still adds `kUSBOptionBitOpenExclusivelyMask`; the false argument merely omits `kIOServiceSeize`.

Source:
https://github.com/opensource-apple/IOUSBFamily/blob/master/IOUSBUserClient/Classes/IOUSBInterfaceUserClient.cpp

Thus:
- ordinary open requests an exclusive session but does not ask the system to force another client closed;
- seize adds the separate force-close request;
- this project permits ordinary open only and never permits seize.

## Mbox 2 decision procedure

1. Read `UsbExclusiveOwner` from the IOUSBHostInterface registry entries for interfaces 2, 4 and 5.
2. If it names `usbaudiod` on any required interface, record the ownership conflict and stop. Do not attempt an open, send a request, change an alternate setting, or try to detach the system driver.
3. If the property is absent, record that the property did not identify an exclusive owner; absence alone is not proof that an open will succeed.
4. Only if still necessary, and only after the user separately approves, consider an ordinary one-interface open/immediate-close test. If it returns `kIOReturnExclusiveAccess`, stop. Never retry with seize.

The current diagnostic wrapper calls `USBInterfaceOpen`; it is an ordinary exclusive open. The existing multi-interface diagnostic routine is not suitable as the first test because it may retain successful handles while reporting other failures. Any future test must use a dedicated one-interface probe with guaranteed close/release on every path.

## Evidence boundary

- The 19 November 2026 IORegistry capture is historical and must not be represented as a current live state.
- The capture did show `usbaudiod` as the named exclusive owner of interfaces 2, 4 and 5 at that time.
- Interface 6 was separately opened using ordinary access and immediately released in the earlier diagnostic session.
- No new USB operation was performed for this note.
- No claim is made about the current owner until a fresh read is made.
