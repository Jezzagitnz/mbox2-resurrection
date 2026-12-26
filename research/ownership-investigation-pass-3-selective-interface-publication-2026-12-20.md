# Mbox 2 ownership investigation — pass 3

Date: 2026-12-20  
Branch: `design/mbox2-integrated-replacement`  
Scope: verify whether a normal user-space process can reproduce the original driver's selective interface registration after a no-match configuration change.

## Executive finding

The original driver's selective interface rematch is now better understood, and the main weakness in the proposed user-space handoff is exposed.

The original kernel driver can enumerate the newly instantiated interface objects directly from its `IOUSBDevice` provider, then call the kernel-only `IOService::registerService(2)` on selected interface objects. Its engine also directly iterates the device's interface objects and filters by interface number.

The public macOS IOUSBHost *app framework* exposes `configureWithValue:matchInterfaces:error:`, but its documented `IOUSBHostDevice` Objective-C API does not expose the DriverKit `CreateInterfaceIterator` / `CopyInterface` methods. Those iterator methods are documented on the DriverKit C++ `IOUSBHostDevice` class. The old IOUSBLib API has a `CreateInterfaceIterator`, but Apple documents it as an iterator over interface services; it does not provide a way to call `IOService::registerService` on an unpublished interface.

Therefore, the proposed sequence — configure with matching disabled, then enumerate the unpublished children from an ordinary app and open them through IOUSBLib — is **not established by public API documentation**. The missing piece is not isochronous transfer support; IOUSBLib has that. It is obtaining a usable user-space interface service after deliberately suppressing matching.

## New original-driver evidence

The preserved Mavericks disassembly provides three useful details:

1. `MaudioShDrRayUsbDevice::UsbSetConfiguration(unsigned char, bool)` is called with `(1, false)` during device initialisation.
2. `MaudioShDrRayUsbEngine::CreateAudioInterfaceServices()` obtains the USB device provider, calls its interface iterator, reads each interface number, and selects only the configured stream-interface numbers before creating the driver's interface-service wrappers.
3. `MaudioShDrRayUsbEngine::ReacquireInterfaces()` repeats the device-level interface iteration and updates existing service wrappers with the matching interface objects.

The separate `UsbRematchInterface(unsigned char)` routine, already identified in the previous investigation, explicitly calls `IOService::registerService(2)` for the selected interface object. Taken together, the original driver is doing more than merely setting a configuration flag: it has kernel-level access to the unregistered child objects and can selectively publish them.

The wrapper body for `UsbSetConfiguration` at the indexed address is still not present in the preserved text disassembly. The exact forwarding of the Boolean argument is therefore still inferred from the wrapper signature, call site, Apple kernel method signature, and following rematch operations. It is high-confidence but not yet instruction-level proof.

## API boundary: three different iterators / mechanisms

### 1. Kernel IOUSBDevice iterator

Apple's open-source IOUSBFamily header documents `IOUSBDevice::FindNextInterface` and `CreateInterfaceIterator` as direct methods on the kernel device object. The same header documents that `SetConfiguration` instantiates new `IOUSBInterface` objects and accepts `startInterfaceMatching` to decide whether IOKit begins matching drivers for them.

This is the mechanism the original kernel driver can use. An ordinary application cannot call these kernel C++ methods or obtain the raw `IOUSBInterface*` objects.

### 2. Legacy IOUSBLib iterator

Apple's `IOUSBLib.h` exposes `IOUSBDeviceInterface::CreateInterfaceIterator` to user space. It returns an IOKit iterator for interface services, and the API can be used without opening the device.

This is useful for enumerating interfaces that are available as IOKit services. However, the public API does not document that it can retrieve child objects which were instantiated but intentionally not registered for matching. Nor does it expose a user-space equivalent of `IOService::registerService`.

The important unresolved experiment is whether this legacy iterator can still see the Mbox interface objects after `configureWithValue(1, matchInterfaces:false)`. No such configuration change has been performed. Do not assume the iterator will return them.

### 3. IOUSBHost DriverKit iterator versus IOUSBHost app framework

Apple's DriverKit `IOUSBHostDevice` C++ class documents `CreateInterfaceIterator`, `CopyInterface`, and `DestroyInterfaceIterator` for retrieving `IOUSBHostInterface` child objects.

The separate IOUSBHost framework used by ordinary macOS applications exposes an Objective-C `IOUSBHostDevice` class. Apple's published class reference documents device discovery, descriptors, control requests, configuration, and reset, but does not list the DriverKit child-interface iterator methods. The similar class names must not be treated as proof that the DriverKit API is callable from an ordinary app.

Apple describes IOUSBHost as a way to create host-mode user-space drivers for custom and non-class-compliant devices, and its `IOUSBHostPipe` supports isochronous transfers. That confirms a modern user-space audio transport is possible in principle when the app can obtain an interface service. It does not solve selective publication after `matchInterfaces:false`.

## What this changes in the design

The previous pass described a plausible hybrid sequence:

- modern IOUSBHost device client;
- `configureWithValue(1, matchInterfaces:false)`;
- legacy IOUSBLib interface iterator;
- open interfaces 2, 4, and 5;
- later restore matching.

This is now classified as a **testable hypothesis, not an established supported handoff**. The legacy iterator may or may not see unpublished child services. A successful parent-device access probe alone cannot answer that.

There are two realistic routes left:

### Route A — prove the legacy iterator can see unmatched children

This is the smallest decisive test, but it necessarily requires a configuration change on the physical Mbox. It would terminate the existing interface services and send `SET_CONFIGURATION` for configuration 1. It is not read-only and must only be run after explicit user approval, with the Mbox connected and a recovery/restore plan.

The test should be isolated and minimal:
1. Record current device and CoreAudio state.
2. Open the ordinary parent-device client.
3. Call `configureWithValue(1, matchInterfaces:false)` exactly once.
4. Immediately run the legacy device-interface iterator and report every interface number and class tuple found.
5. Do not open interfaces, send vendor setup requests, start audio, or issue a second configuration change automatically.
6. If enumeration fails, report the exact error and leave restoration to a separately confirmed action. If it succeeds, stop before opening audio interfaces and assess whether the result is repeatable and recoverable.

This test has not been implemented or run. It is the shortest experiment that could rescue the no-DriverKit handoff idea.

### Route B — a DriverKit function driver

The DriverKit `IOUSBHostDevice` API has the child iterator required to obtain the interfaces while using the no-match configuration route. A DriverKit function driver could therefore reproduce the original selective access pattern using modern USB host objects and their isochronous pipes.

This is a much larger implementation and introduces packaging, system-extension approval, and entitlement/signing questions. It does not require a SIP-disabled kernel extension, but the practical developer-signing and installation requirements must be checked before treating it as a viable path for this user. It should not be assumed to be free of Apple's developer-account constraints.

## Isochronous transport remains technically available

Apple's open-source `IOUSBLib.h` includes `IOUSBInterfaceInterface500` asynchronous isochronous read/write calls and later low-latency interface versions. Apple's IOUSBHost framework also provides `IOUSBHostPipe` with isochronous I/O. Thus the 24-bit audio data path has plausible transport primitives on either stack. Interface ownership and discovery are still the gating problem.

## Safety and experiment status

No hardware operation was performed during this pass. No USB request, configuration change, reset, capture, seize, or audio-interface open was initiated.

The standalone parent-device access probe remains a non-root, no-request diagnostic. Its result would only establish parent-session creation; it would not prove that the no-match interface iterator route works.

## Pass-3 viability verdict

**Partially viable, but the ordinary-app selective-handoff route is now doubtful rather than promising.**

- The non-disruptive interface-6 endpoint-zero path remains viable for a carefully bounded firmware-status experiment.
- The original driver’s selective registration strategy is confirmed at the architectural level: kernel-level enumeration plus selective `registerService`.
- Public macOS supports the no-match configuration transition, but no documented ordinary-app API has yet been found that both retrieves the unregistered interface children and selectively publishes them.
- The legacy IOUSBLib iterator is the one remaining low-complexity uncertainty. It needs a deliberately approved hardware test before this route can be accepted or rejected.
- DriverKit provides a documented iterator and modern isochronous transport, but developer-signing, entitlement, and installation constraints remain to be assessed.
- Simultaneous sharing with `usbaudiod` is still not demonstrated. The no-match configuration route is a teardown/handoff, not coexistence.

The ownership problem is **not solved**. The most useful next step is to resolve whether the legacy iterator sees the child interfaces after a no-match configuration transition. Until that test is approved and run, do not add automatic reconfiguration to the app.


## Important correction: DriverKit is not a fallback for this audio device

A further check of Apple's current DriverKit documentation changes the fallback assessment. Apple's article *Creating a Driver Using the DriverKit SDK* explicitly says DriverKit does not support USB devices that manipulate audio, and directs developers to a kernel extension for those devices. The Mbox 2 is precisely a USB audio interface. Consequently, although the DriverKit API documents the interface iterator we were looking for, a USBDriverKit function driver is **not a supported implementation route for the Mbox 2 audio function**. It should not be treated as a viable way around the ownership problem. This also conflicts with the user's requirement to avoid a kernel extension and SIP changes, so Route B above is closed for this project.

Apple's entitlement guidance also requires requesting DriverKit and transport-specific entitlements from Apple and using a System Extension-enabled host app; it is not simply a freely self-signed command-line helper. But the explicit USB-audio limitation is already decisive, independent of signing.

## Additional ordinary-app avenue to investigate: direct IOKit child traversal

One ordinary-app possibility remains before rejecting the no-match route. The IOUSBHost framework's Objective-C device class does not list the DriverKit iterator methods, but the app can obtain the underlying device `io_service_t` and use generic IOKit registry traversal APIs. The next question is whether the newly instantiated, deliberately unmatched `IOUSBHostInterface` child objects remain reachable as direct children in the IOService registry plane even though matching has been suppressed.

This is distinct from asking the legacy IOUSBLib `CreateInterfaceIterator` to return them. A no-hardware-change baseline can first verify that the current parent device's child tree is enumerable from the ordinary app. The decisive post-configuration check would then inspect the same parent service's direct children after `configureWithValue(1, matchInterfaces:false)`, without opening any child or sending any further USB request. If the interface entries remain addressable, the app may be able to initialise an `IOUSBHostInterface` client directly from the child service. If they disappear from the registry or cannot be opened, this route fails.

This remains a hypothesis: Apple documents the configuration flag and DriverKit iterator, but does not explicitly guarantee the visibility or user-client accessibility of unregistered interface children through generic registry traversal. It is a better next research/test target than assuming the legacy iterator will work.

## Revised pass-3 verdict

**Partially viable, with one ordinary-app experiment left; DriverKit is not a valid audio fallback.**

The only candidate for the user's no-kext/no-SIP requirements is now the ordinary macOS IOUSBHost app route, contingent on discovering and opening the unmatched interface children after a controlled configuration change. The first safe step is a read-only direct-child enumeration in the standalone probe; the later post-change test requires explicit hardware approval because it sends `SET_CONFIGURATION` and tears down current child services. The interface-6 control path remains the non-disruptive route and should be tested first.
