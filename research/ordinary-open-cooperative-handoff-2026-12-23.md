# Ordinary-open cooperative USB interface handoff

Date: 2026-12-23

## Finding

There is a documented IOKit open-notification path that is distinct from seize/capture:

- A normal `IOService::open()` broadcasts `kIOMessageServiceIsAttemptingOpen` to clients registered for `kIOGeneralInterest` before it checks whether the service is already exclusively owned.
- If the service is already open, an ordinary open still fails unless the existing owner voluntarily closes.
- When the owner closes, interested parties receive `kIOMessageServiceWasClosed`.
- The caller can wait for that close notification and make one bounded retry using the same ordinary open operation.

The current XNU `IOService::open` implementation explicitly broadcasts `kIOMessageServiceIsAttemptingOpen` to `kIOGeneralInterest` clients before it checks exclusive ownership. Its `serviceOpenMessageApplier` passes the open options through `messageArgument` as a pointer-sized integer. `IOService.h` defines `kIOServiceSeize` as bit `0x1`, so the observer can distinguish an ordinary options-0 request from a seize request without issuing one itself.

The source also clarifies an important limitation: an ordinary open does **not** ask the current owner to close. `handleOpen()` simply fails when `__owner` is non-null. Only the seize branch sends `kIOMessageServiceIsRequestingClose`, and it sends that message directly to the current owner rather than broadcasting it to general-interest observers. If the owner voluntarily closes after seeing `kIOMessageServiceIsAttemptingOpen`, `IOService::close()` then broadcasts `kIOMessageServiceWasClosed` to interested clients. Therefore our cooperative route depends entirely on the existing owner independently choosing to react to the ordinary attempting-open notification; IOKit does not perform a handoff automatically. The diagnostic can observe AttemptingOpen and WasClosed, but it cannot observe the owner's private RequestingClose message. The seize bit in AttemptingOpen is sufficient to flag that another client requested the stronger path.

References:
- XNU `IOService::open` and `handleOpen`: https://github.com/apple-oss-distributions/xnu/blob/main/iokit/Kernel/IOService.cpp
- IOKit interest notification API: https://developer.apple.com/documentation/iokit/1514866-ioserviceaddinterestnotification
- IOKit notification messages: https://github.com/apple-oss-distributions/IOKitUser/blob/main/IOKitLib.h
- Classic USB arbitration documentation: https://leopard-adc.pepas.com/documentation/DeviceDrivers/Conceptual/ClassicUSBDeviceArb/

## Legacy USB arbitration evidence

The Classic USB arbitration documentation distinguishes:

- `USBInterfaceOpen()` / `USBDeviceOpen()`: sends `kIOMessageServiceIsAttemptingOpen` with argument 0. A cooperative driver may release if it is idle.
- `USBInterfaceOpenSeize()` / `USBDeviceOpenSeize()`: sends an attempting-open message with argument 1 and triggers the stronger `kIOMessageServiceIsRequestingClose` path.

The Mbox 2 project must use only the first form. No seize call, capture option, forced termination, or privileged ownership change is permitted. The app now records whether another client's attempting-open notification carries `kIOServiceSeize` (`0x1`); this is observation only, not a seize operation by the app.

## Modern IOUSBHost relationship

Apple documents that `IOUSBHostObject.initWithIOService:options:queue:error:interestHandler:` establishes exclusive ownership and fails if the service is already open for exclusive access. Its `IOUSBHostObjectInitOptionsNone` value is the default; `deviceCapture` terminates existing drivers and is prohibited here. The `deviceSeize` option is also excluded by the project rules.

References:
- IOUSBHost object initializer: https://developer.apple.com/documentation/iousbhost/iousbhostobject/initwithioservice%3Aoptions%3Aqueue%3Aerror%3Ainteresthandler
- IOUSBHost options: https://developer.apple.com/documentation/iousbhost/iousbhostobjectinitoptions
- Device capture semantics: https://developer.apple.com/documentation/iousbhost/iousbhostobjectinitoptions/devicecapture

The working hypothesis is that the ordinary `IOUSBHostInterface` initialization path reaches the normal IOKit service-open notification mechanism. The legacy `USBInterfaceOpen` path is also expected to emit the ordinary attempting-open notification. The exact modern `IOUSBHost` notification sequence and whether Apple's `usbaudiod` responds are not established by public source. Historical AppleUSBAudio 273.4.1 source does not handle AttemptingOpen, which lowers confidence in the cooperative path for the older driver but does not establish modern `usbaudiod` behaviour.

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


## App implementation status

A bounded diagnostic has now been added to the Mbox 2 Control app:

- Registers `IOServiceAddInterestNotification` for `kIOGeneralInterest` on the interface service before attempting access.
- Uses ordinary `IOUSBHostInterface` initialization with `IOUSBHostObjectInitOptionsNone` (raw value 0).
- Records the ordinary attempting-open notification and reads the XNU open-options value passed in `messageArgument`.
- Flags a separate client's `kIOServiceSeize` option bit (`0x1`) if observed; the diagnostic itself always opens with options 0.
- If the initial open fails, waits up to 1 second for `kIOMessageServiceWasClosed`.
- Retries the ordinary open exactly once, and only after that close notification.
- Immediately destroys a successful interface object and stops on the first unavailable interface.
- Exposes the experiment as a separately confirmed Diagnostics action, before the more disruptive no-match configuration handoff.
- Prevents this diagnostic from overlapping other USB ownership tests.

The diagnostic does not call any seize or capture API. It sends no configuration request, selects no alternate setting, obtains no pipe, and submits no USB transfer. Its only possible effect on the existing owner is the standard notification generated by an ordinary open attempt; if the owner chooses to close, the app observes that close and retries. The bounded 500 ms hold can reveal a second service open attempt while our ordinary handle is held, but it does not prove long-term ownership.

The latest implementation is in draft PR #46. Its macOS app build and interface-control compile checks are still queued; the actual response of Apple's `usbaudiod` remains the key runtime unknown.

Notification interpretation: `kIOMessageServiceWasClosed` reports that the IOKit service was closed; it does not identify the closing client in the callback. Because the first ordinary open failed while the service was exclusively owned, a WasClosed event immediately after the attempt is strong evidence of a cooperative release, but the app reports the event itself rather than claiming to identify the actor.

## Swift SDK notification constant detail

The macOS 27 SDK's `IOMessage.h` defines these values through the `iokit_common_msg()` macro. Swift cannot import that macro expansion ("structure not supported"), so the app uses the exact UInt32 values from the header:
- `kIOMessageServiceIsAttemptingOpen`: `0xE0000101`
- `kIOMessageServiceWasClosed`: `0xE0000110`

The interface-control CI first caught this importer limitation during Swift type-checking. The app now uses project-prefixed constants with those values; the follow-up compile is pending.


## Refined XNU arbitration interpretation

The current XNU implementation makes the expected sequence precise:

1. Every call to `IOService::open` broadcasts `kIOMessageServiceIsAttemptingOpen` to general-interest observers before exclusive-open arbitration. The message argument carries the requested open options.
2. If an owner already exists, an ordinary open (options 0) simply fails. It does not send any close request to the owner and does not ask IOKit to release it.
3. A seize open sends `kIOMessageServiceIsRequestingClose` directly to the current owner. That message is not broadcast to unrelated general-interest observers. The seize option is nevertheless visible in the earlier AttemptingOpen broadcast.
4. Only after a client actually closes does `IOService::close` broadcast `kIOMessageServiceWasClosed` to interested observers.

This means the app's diagnostic is a passive observer of a possible voluntary response, not a cooperative handoff mechanism supplied by IOKit. If `usbaudiod` ignores AttemptingOpen, no WasClosed event should be expected and the ordinary open will fail. This is precisely what the bounded test is intended to establish without invoking seize.
