# Ordinary-open cooperative USB interface handoff

Date: 2026-12-23

## Finding

There is a documented IOKit open-notification path that is distinct from seize/capture:

- A normal `IOService::open()` broadcasts `kIOMessageServiceIsAttemptingOpen` to clients registered for `kIOGeneralInterest` before it checks whether the service is already exclusively owned.
- If the service is already open, an ordinary open still fails unless the existing owner voluntarily closes.
- When the owner closes, interested parties receive `kIOMessageServiceWasClosed`.
- The caller can wait for that close notification and make one bounded retry using the same ordinary open operation.

The current XNU `IOService::open` implementation explicitly sends `kIOMessageServiceIsAttemptingOpen` before `handleOpen()`. The current `handleOpen()` implementation only sends `kIOMessageServiceIsRequestingClose` when the caller sets the seize option. Thus the attempting-open notification is the non-seize path; the requesting-close notification is not.

References:
- XNU `IOService::open` and `handleOpen`: https://github.com/apple-oss-distributions/xnu/blob/main/iokit/Kernel/IOService.cpp
- IOKit interest notification API: https://developer.apple.com/documentation/iokit/1514866-ioserviceaddinterestnotification
- IOKit notification messages: https://github.com/apple-oss-distributions/IOKitUser/blob/main/IOKitLib.h
- Classic USB arbitration documentation: https://leopard-adc.pepas.com/documentation/DeviceDrivers/Conceptual/ClassicUSBDeviceArb/

## Legacy USB arbitration evidence

The Classic USB arbitration documentation distinguishes:

- `USBInterfaceOpen()` / `USBDeviceOpen()`: sends `kIOMessageServiceIsAttemptingOpen` with argument 0. A cooperative driver may release if it is idle.
- `USBInterfaceOpenSeize()` / `USBDeviceOpenSeize()`: sends an attempting-open message with argument 1 and triggers the stronger `kIOMessageServiceIsRequestingClose` path.

The Mbox 2 project must use only the first form. No seize call, capture option, forced termination, or privileged ownership change is permitted.

## Modern IOUSBHost relationship

Apple documents that `IOUSBHostObject.initWithIOService:options:queue:error:interestHandler:` establishes exclusive ownership and fails if the service is already open for exclusive access. Its `IOUSBHostObjectInitOptionsNone` value is the default; `deviceCapture` terminates existing drivers and is prohibited here. The `deviceSeize` option is also excluded by the project rules.

References:
- IOUSBHost object initializer: https://developer.apple.com/documentation/iousbhost/iousbhostobject/initwithioservice%3Aoptions%3Aqueue%3Aerror%3Ainteresthandler
- IOUSBHost options: https://developer.apple.com/documentation/iousbhost/iousbhostobjectinitoptions
- Device capture semantics: https://developer.apple.com/documentation/iousbhost/iousbhostobjectinitoptions/devicecapture

The working hypothesis is that the ordinary `IOUSBHostInterface` initialization path reaches the normal IOKit service-open notification mechanism. The legacy `USBInterfaceOpen` path is also expected to emit the ordinary attempting-open notification. The exact modern `IOUSBHost` notification sequence and whether Apple's `usbaudiod` responds are not established by public source.

## Proposed diagnostic

Add a separate, explicit Diagnostics action that:

1. Registers `IOServiceAddInterestNotification` for `kIOGeneralInterest` on one target interface service.
2. Attempts exactly one ordinary open using `IOUSBHostObjectInitOptionsNone` (or the existing ordinary `USBInterfaceOpen` path).
3. If the open fails, waits for a bounded `kIOMessageServiceWasClosed` notification.
4. Retries the same ordinary open exactly once only if that close notification arrives.
5. Immediately destroys/closes the interface after a successful probe.
6. Stops on the first interface that cannot be opened; no repeated polling, seize, capture, alternate-setting change, pipe creation, USB transfer, or reset.

This is a cooperative request, not a forced takeover. It may cause the current USB audio owner to voluntarily stop using the interface if it supports the notification and considers itself idle. The diagnostic therefore needs an explicit user confirmation and a clear warning that the system's USB audio stream may briefly disappear.

## Expected outcomes

- **Immediate open succeeds:** interface was already available.
- **Initial open fails, WasClosed arrives, retry succeeds:** strong evidence that the owner cooperatively released the interface in response to an ordinary open attempt.
- **Initial open fails, WasClosed arrives, retry fails:** an owner closed, but another owner or policy still blocks access.
- **No WasClosed arrives before timeout:** current owner did not release in response, or the modern path did not deliver/observe the notification. Do not escalate automatically.
- **Notification registration fails:** report unsupported and stop; do not attempt any stronger access mode.

## What must be verified

The key unknown is whether the modern `usbaudiod` process registers for and honors `kIOMessageServiceIsAttemptingOpen` on the Mbox 2 streaming interface services. Its source is not public. The Jan 8 hardware session should test one interface at a time, beginning with interface 2, and capture the exact notification sequence and open result.

This path is now the first ordinary-ownership experiment to prioritize. It does not replace the no-match configuration handoff test, but should be tested before that more disruptive path.
