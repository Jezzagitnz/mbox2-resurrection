# Post-handoff interface enumeration and ordinary-open probe — 23 December 2026

## Why this test is needed

The Mbox 2 audio-interface ownership question is not answered by a successful device-level configuration request or by an IORegistry snapshot alone. The custom engine needs a real interface client and endpoint pipes before it can submit isochronous audio requests.

Apple documents that an `IOUSBHostObject` initialised from an `io_service_t` establishes exclusive ownership of that service. If the kernel interface is already open for exclusive access, initialisation fails. Apple's `IOUSBHostPipe` transfer API therefore cannot be treated as a way to share an interface currently held by `usbaudiod`.

## Important API distinction

There are two similarly named API families:

1. **The user-space IOUSBHost framework used by this app.** Its `IOUSBHostDevice.configureWithValue(_:matchInterfaces:error:)` selects a configuration and controls whether the new interfaces are registered for matching. The user-space `IOUSBHostInterface` object is created from an existing interface service via `initWithIOService`; the user-space `IOUSBHostDevice` class reference does not provide the DriverKit interface-iterator methods.
2. **USBDriverKit.** Its separate `IOUSBHostDevice` class documents `CreateInterfaceIterator` and `CopyInterface`. Those are DriverKit APIs and must not be mistaken for methods available to this ordinary app process. DriverKit remains excluded from the current implementation plan.

The app has two separate ordinary interface routes: modern `IOUSBHostInterface.initWithIOService` from `IOUSBHostInterface` services, and legacy `IOUSBDeviceInterface`'s `CreateInterfaceIterator` followed by `USBInterfaceOpen`. The post-handoff diagnostic tests both, modern IOUSBHost first because that is the API used by the new asynchronous pipe transport.

## New diagnostic implementation

After, and only after, this app successfully completes the explicit no-match configuration handoff, Diagnostics now offers **Probe host + legacy interface access**.

The probe:

- Enumerates the expected default audio interfaces in order: 2, 4, then 5.
- Uses ordinary `USBInterfaceOpen`; no seize/capture method exists in this path.
- Opens one interface and immediately calls ordinary `USBInterfaceClose`, then releases the interface object.
- Does not obtain endpoint pipes, select an alternate setting, send a control or isochronous request, or start audio.
- Stops at the first missing interface, failed open, or failed close; it does not probe around an ownership failure.
- Reports interface enumeration, open, and close outcomes separately.
- Is a separate confirmation-gated operation. It is never run automatically after the no-match handoff.

This makes the no-match experiment more informative: a successful `SET_CONFIGURATION(1, matchInterfaces=false)` followed by an ordinary open of interfaces 2, 4, and 5 would establish a viable route to the next driver layer. If either ordinary interface path reports exclusive access or no service, the test stops and the project does not escalate to seizure or terminate `usbaudiod`.

## What remains unknown

The no-match option requests that the system skip interface matching. Apple's public API documentation does not promise that the app will receive usable legacy IOUSBLib interface services afterwards. The registry snapshot and the legacy interface iterator therefore both need to be observed in the actual test. Possible outcomes include:

- Interface services remain enumerable and ordinary opens succeed: the direct user-space transport route remains viable.
- Interface services are not enumerable: this no-match route does not provide the interface service needed by the app.
- Services are enumerable but ordinary open returns exclusive access: another client still owns the interface; stop.
- An interface opens but does not close cleanly: stop and investigate before any further operation.

## References

- Apple IOUSBHost object initialisation and exclusive-access behaviour: https://developer.apple.com/documentation/iousbhost/iousbhostobject/initwithioservice%3Aqueue%3Aerror%3Ainteresthandler%3A
- Apple IOUSBHostDevice configuration matching option: https://developer.apple.com/documentation/iousbhost/iousbhostdevice/configurewithvalue%3Amatchinterfaces%3Aerror%3A
- Apple user-space IOUSBHostInterface: https://developer.apple.com/documentation/iousbhost/iousbhostinterface
- Apple USBDriverKit IOUSBHostDevice interface iterator (different API family): https://developer.apple.com/documentation/usbdriverkit/iousbhostdevice

## Validation boundary

This is implementation and API analysis only. No Mbox 2 was accessed. The no-match configuration operation, interface enumeration, ordinary opens/closes, endpoint transfers, alternate-setting changes, reset, and firmware operations have not been run on hardware. The new diagnostic must only be run after the user explicitly approves the no-match handoff and then the separate ordinary open/close probe.
