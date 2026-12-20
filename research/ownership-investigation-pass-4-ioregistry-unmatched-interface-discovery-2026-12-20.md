# Mbox 2 ownership investigation — pass 4

Date: 2026-12-20  
Branch: `design/mbox2-integrated-replacement`  
Scope: determine whether ordinary IOKit registry traversal can find interface services that have not been registered for matching.

## Executive finding

A new public user-space API path materially improves the no-match handoff hypothesis.

Apple exposes `IORegistryEntryGetChildIterator` and `IORegistryEntryCreateIterator` to ordinary user-space clients. These traverse registry entries in a selected plane; they are not limited to the registered-service lookup performed by `IOServiceGetMatchingServices`.

The open-source IOKit user-space header explicitly says `IOServiceGetMatchingServices` finds only services whose `registerService()` method has been invoked, and that an iterator created by `IORegistryEntryCreateIterator()` can find services that are not yet registered. The XNU implementation of `IOService::registerService()` describes the method as publishing an instance for matching and checks that the object is already a member of the IOService registry plane before it proceeds.

Combined with Apple's IOUSBFamily header, which says `SetConfiguration` instantiates all interface objects and its Boolean controls whether matching begins, this gives us a plausible way for an ordinary app to find the unmatched interface objects without calling kernel methods:

1. Obtain the ordinary IOUSBHostDevice client and its underlying `io_service_t`.
2. After a separately approved `configureWithValue(1, matchInterfaces:false)`, walk the device's IOService-plane registry descendants with `IORegistryEntryCreateIterator` (or direct child iterators).
3. Identify the `IOUSBHostInterface` entries by class and interface-number properties.
4. Attempt to create ordinary `IOUSBHostInterface` clients from those service handles using the public `IOUSBHostObject.initWithIOService` API.
5. If successful, use the modern IOUSBHost pipes for the audio endpoints; do not try to publish the services or call `registerService`.

This is a much stronger path than the previous idea of using IOUSBLib's `CreateInterfaceIterator`, because it directly addresses the difference between registered and unregistered services. It is still untested on this Mbox and target macOS release.

## Why the registry iterator matters

- `IORegistryEntryGetChildIterator` returns an iterator over a registry entry's child entries in a plane.
- `IORegistryEntryCreateIterator` can recursively walk descendants of a registry entry.
- `IOServiceGetMatchingServices` only returns registered services. Apple's IOKit user-space header explicitly directs clients to registry iterators for services that have not yet been registered.
- XNU's `IOService::registerService()` implementation describes registration as publishing an instance for matching and first verifies that the service is already in the IOService registry plane.
- Apple's IOUSBFamily `IOUSBDevice::SetConfiguration` header says the configuration change instantiates all interface objects, while `startInterfaceMatching=false` suppresses matching. The objects are therefore expected to exist before publication/matching.

The implication is that suppressing matching should not necessarily make the interface objects disappear from the registry tree. It should suppress driver matching. The user-space iterator may be able to retrieve their service handles directly.

## Why this can avoid the legacy user-client limitation

The IOUSBHost framework's Objective-C `IOUSBHostObject.initWithIOService` accepts an `io_service_t` representing either an `IOUSBHostDevice` or an `IOUSBHostInterface`. It establishes a communication channel to the kernel and fails if that service is already open for exclusive access.

After a no-match configuration transition, the prior child interfaces are terminated. If the replacement interface services remain in the registry tree but have no matched driver, an ordinary app may be able to create the IOUSBHostInterface clients directly from the enumerated service handles. This uses the public IOUSBHost app framework, not the DriverKit C++ iterator methods.

Apple's IOUSBHost framework is explicitly designed for host-mode user-space drivers and supports non-class-compliant USB devices, including audio devices. Its IOUSBHostPipe supports isochronous input/output. This route therefore retains the preferred user-space architecture and does not require DriverKit.

## DriverKit route closed

Apple's current DriverKit guide explicitly states that DriverKit does not support USB devices that manipulate audio and directs developers to a kernel extension for those devices. The Mbox 2 is a USB audio interface. The DriverKit C++ iterator is therefore not a valid supported fallback for this project, and it conflicts with the no-kext/no-SIP requirement. It is excluded.

## Probe change

The standalone non-root IOUSBHost access probe now includes a read-only recursive IOService-plane descendant listing from the target Mbox device service. It prints each descendant's class and any available interface-number/alternate-setting properties before creating and destroying the ordinary IOUSBHostDevice client.

This read-only baseline will establish whether the current device service tree exposes the interface entries to an ordinary process while Apple's audio service is attached. It sends no USB request, changes no configuration, and opens no interface.

The baseline is not the decisive test: the key question is whether the same traversal can find replacement interface entries after a no-match configuration transition. That later test remains a separate, explicitly approved hardware operation.

## Exact next experiment

### Phase 1 — safe baseline (read-only registry inspection + parent client check)

- Mbox connected.
- Run the standalone probe as the normal logged-in user, never as root.
- Record all IOService-plane descendant class names and interface numbers.
- Record the parent IOUSBHostDevice client result.
- No USB request, configuration change, reset, interface open, capture, or seize.

This is a hardware-connected diagnostic but it does not send USB traffic or alter device state. It still requires the user's explicit approval before running.

### Phase 2 — no-match interface discovery (state-changing, separate approval required)

- Record the current Audio MIDI Setup/CoreAudio state and USB service identity.
- Create the ordinary parent IOUSBHostDevice client with options none.
- Call `configureWithValue(1, matchInterfaces:false)` once.
- Enumerate the parent device's service-plane descendants directly.
- Report whether interface 2, 4, 5 and 6 child services exist and their class/property details.
- Do not open interfaces or send vendor requests in this phase.
- Do not automatically restore matching. A restoration operation must be separately confirmed and its effect reported.

This sends USB `SET_CONFIGURATION` and terminates the current child interface services. It is not a read-only check. No such operation has been performed.

If the new interface entries are present, the next separate test is an ordinary `IOUSBHostInterface` client open on a single selected interface, starting with interface 6 or another low-risk choice. Do not jump directly to streaming interfaces or isochronous I/O.

## Revised viability verdict

**Still viable, with a concrete ordinary-app route now identified but not yet tested.**

- The key design is now: parent IOUSBHost device client → no-match configuration → direct IORegistry traversal → ordinary IOUSBHostInterface client → IOUSBHostPipe isochronous transport.
- This could reproduce the original driver's selective access without kernel-level `registerService`, device capture, interface seize, a kernel extension, DriverKit, or SIP changes.
- The route still requires a controlled configuration transition, so it is a managed teardown/handoff, not simultaneous sharing with `usbaudiod`.
- The read-only probe has been extended to collect the baseline registry tree. Its CI build is pending/required before use.
- The decisive unknown is whether the unmatched interface entries remain discoverable and can be opened by the IOUSBHost app framework after the no-match transition.
- The interface-6 endpoint-zero path remains the least disruptive first test. No hardware operation was performed during this pass.


## Confirmed Objective-C bridge from registry entry to USB interface client

Apple's IOUSBHost framework documentation supplies the remaining object-construction link: `IOUSBHostObject.ioService` is the underlying `io_service_t`, and `initWithIOService:options:queue:error:interestHandler:` explicitly accepts a service representing either an `IOUSBHostDevice` or an `IOUSBHostInterface`. Therefore, if direct registry traversal returns an interface service handle after the no-match transition, the app can pass that exact handle to the public `IOUSBHostInterface` initializer. The initializer's exclusivity rule is useful here: it rejects a service already open for exclusive access, which should distinguish an interface still held by another client from an available unmatched child.

This makes the candidate route complete at the API-surface level:

- enumerate the device's registry descendants with public IOKit APIs;
- identify interface children and read their interface-number properties;
- initialise an IOUSBHostInterface from the returned `io_service_t`;
- obtain endpoint pipes and perform isochronous transfers through the IOUSBHost framework.

The only remaining blocker is runtime behaviour on the actual Mbox/macOS combination: whether the interface child entries remain in the service plane after `matchInterfaces:false`, and whether IOUSBHostObject can open one.

## CI note

The first build of the extended read-only registry probe caught one Swift formatting type error (the interface properties are imported as `UInt16`, not `NSNumber`). The source was corrected to format the value with `String(UInt16)`. The original compile job's separate app-source checks passed; the standalone binary job failed only on that type error. The corrected source has been committed, and a successful build of that exact corrected revision is still required before anyone runs the probe.


## Independent implementation evidence: Lighter

A separate macOS USB passthrough project, Lighter, implements the exact registry-to-interface object path in ordinary Objective-C:

- It calls IORegistryEntryGetChildIterator(device.ioService, kIOServicePlane, ...).
- It tests each child with IOObjectConformsTo(child, "IOUSBHostInterface").
- It initialises IOUSBHostInterface directly from that child io_service_t.
- It reads the interface number from interfaceDescriptor->bInterfaceNumber.
- It obtains endpoint pipes with copyPipeWithAddress.

Source: https://github.com/fieldwork-ai/lighter/blob/main/crates/lighter-vmm/src/usb/iousb.m

This independently validates that direct child enumeration and direct IOUSBHostInterface initialisation are a real, working macOS implementation pattern, not merely a theoretical interpretation of Apple's APIs. It also suggests our probe should treat the interface descriptor on the constructed IOUSBHostInterface object as the authoritative interface number, rather than relying solely on a registry property.

### Important limitation: Lighter seizes the device

Lighter deliberately initialises its parent IOUSBHostDevice with IOUSBHostObjectInitOptionsDeviceSeize. Its comments explain that it asks macOS drivers to let go so the device can be passed to a guest. It then configures the device with matchInterfaces:NO and later opens the interface children. On close it restores the normal configuration and matching.

We must not copy its DeviceSeize behaviour. The useful reusable part is its direct-child enumeration and interface-client construction. The unresolved question for Mbox is whether the same path works after a no-match configuration change when the parent device client is created with IOUSBHostObjectInitOptionsNone, without seizing or capturing the device.

Lighter therefore strengthens the interface discovery and transfer part of our plan, but it does not prove the non-seizing handoff requirement. It is not evidence that usbaudiod can be left running while its interfaces are taken; its implementation explicitly asks macOS to release the device.

## Clarified property and enumeration approach

Apple documents IOUSBHostInterface.createMatchingDictionary... using the registry properties bInterfaceNumber, bInterfaceClass, and related USB descriptor keys. The IOUSBHost interface's own property-key structure separately documents the current alternate setting as bAlternateSetting.

For robust discovery, the final app should:
1. Use IORegistryEntryGetChildIterator for direct children of the device service (the same pattern as Lighter).
2. Filter children with IOObjectConformsTo(..., "IOUSBHostInterface").
3. Construct an IOUSBHostInterface from each matching child service.
4. Read interfaceDescriptor->bInterfaceNumber and bAlternateSetting from the resulting object, rather than assuming every registry property is present.
5. Keep the interface client alive for the duration of transfers and call destroy() before changing configuration.

The existing read-only probe's recursive registry walk remains useful as a baseline diagnostic. The production path should use the direct-child pattern above.

## Updated CI status

The corrected standalone probe compiled successfully in GitHub Actions run 50580419012 on an Apple Silicon macOS 15.8.3 runner. The executable was verified as a Mach-O arm64 binary and passed ad-hoc code-signature verification. Artifact:
https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/50580419012/artifacts/17347033734

This is a build result only, not a hardware test.

## Updated pass-4 verdict

**Still viable as a controlled no-seize user-space handoff, but the no-seize condition remains the critical untested point.**

- Direct child enumeration and IOUSBHostInterface creation are independently demonstrated by Lighter.
- Apple explicitly documents registry iterators for services not yet registered for matching.
- Apple documents the app-framework no-match configuration method and the IOUSBHost interface initializer.
- Lighter's implementation uses DeviceSeize, which is expressly excluded from our design. It does not prove ordinary options-none parent access is sufficient.
- The next decisive hardware experiment remains: create the parent device client with options none; change configuration with matching disabled; enumerate direct child IOUSBHostInterface entries; attempt no interface opens in that first phase. A later separately approved step can test opening one interface.
- This is still a teardown/handoff, not simultaneous sharing with usbaudiod.
- No hardware operation has been performed in this pass.
