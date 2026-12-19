# Apple USB Audio stream-interface timing: implications for the Mbox 2 handshake

**Date:** 19 December 2026  
**Status:** source-level research; historical Apple source, not verified against Tahoe 26 internals.

## New finding

The historical AppleUSBAudio 273.4.1 source shows that opening the USB Audio Streaming interfaces is part of the class driver's *initial device construction*, before the device calls `IOService::registerService`. It is not solely deferred until an application starts playback or recording.

The relevant call path is:

1. `AppleUSBAudioDevice::start()` opens the AudioControl interface and schedules asynchronous hardware initialisation.
2. `protectedInitHardware()` parses the configuration, builds the AudioControl graph, discovers the streams, then calls `createAudioEngines()` and `activateAudioEngines()`.
3. Engine hardware initialisation instantiates an `AppleUSBAudioStream` for each discovered streaming interface.
4. `AppleUSBAudioStream::configureAudioStream()` opens that streaming interface, selects its root alternate setting, and calls `setFormat()` to establish the initial stream format.
5. Only after the engines and superclass hardware initialisation succeed does the device call `IOService::registerService(kIOServiceAsynchronous)`.

The most direct source locations are:
- [AppleUSBAudioDevice.cpp](https://github.com/nickdowell/AppleUSBAudio-273.4.1/blob/master/AppleUSBAudioDevice.cpp): `start` / `protectedInitHardware` (roughly lines 179–501); `createAudioEngines` (roughly 1077 onward); `activateAudioEngines` (roughly 1213 onward).
- [AppleUSBAudioEngine.cpp](https://github.com/nickdowell/AppleUSBAudio-273.4.1/blob/master/AppleUSBAudioEngine.cpp): `initHardware` (roughly line 1001 onward), where stream objects are instantiated and `configureAudioStream()` is called; `performAudioEngineStart` (roughly line 1680 onward), which later queues the isochronous stream work.
- [AppleUSBAudioStream.cpp](https://github.com/nickdowell/AppleUSBAudio-273.4.1/blob/master/AppleUSBAudioStream.cpp): `configureAudioStream` (roughly line 2040 onward), including `mStreamInterface->open(this)`, `SetAlternateInterface(kRootAlternateSetting)`, and `setFormat()`.

There is an important distinction between *opening/configuring* the stream interfaces during initialisation and *starting actual isochronous I/O*. The latter is performed later by `AppleUSBAudioEngine::performAudioEngineStart()`, which calls `AppleUSBAudioStream::startUSBStream()` when the audio engine is started.

## A subtle zero-stream publication path

There is a second important detail in the historical source. `protectedInitHardware()` requires at least one *controlled stream* in the AudioControl graph, but that is not identical to requiring at least one successfully constructed audio engine.

In `AppleUSBAudioDevice::createAudioEngine()`, the driver filters stream interfaces through `interfaceContainsSupportedFormat()`. If the resulting list is empty, the function deliberately returns success without creating an engine (the source comment says this is not treated as an error). The outer `createAudioEngines()` and `activateAudioEngines()` calls can therefore succeed with no engine, after which the device may still reach `registerService()`.

This creates two different failure signatures:

- **No controlled streams / empty AudioControl graph:** initialisation exits before device registration.
- **Controlled streams exist, but no stream interface survives supported-format filtering:** the device can potentially register with no audio engine and therefore no usable streams/channels.

For the Mbox 2 descriptor, the advertised alternate-setting formats are Type I PCM, not Type II AC-3. The historical filter treats non-AC3 formats as supported, so a correctly parsed Mbox PCM descriptor should survive this particular filter. That makes a parser/descriptor interpretation failure a testable possibility, not the leading explanation. The live observer's zero-stream/channel report alone cannot distinguish these cases.

Also note: if an interface does survive the filter, engine `initHardware()` calls `configureAudioStream()`; that routine opens the stream interface, selects the root alternate setting, and calls `setFormat()`. Failure there propagates out of engine initialisation/activation and prevents the device's final registration in this historical path.

## What this changes for our investigation

This makes the handshake timing question sharper:

- If the Mbox's one-byte vendor handshake is required before the streaming interfaces can be opened/configured successfully, it must complete before Apple's `configureAudioStream()` stage.
- A helper that waits until the Mbox appears in Audio MIDI Setup is likely too late: in this historical implementation, service registration follows engine construction and stream-interface setup.
- A successful request sent after publication would not, by itself, make Apple rebuild its already-created streams. A device recovery/rematch or re-enumeration might be needed to cause another initialisation pass, but those are state-changing operations and are not proposed here.
- The historical source does **not** prove the current Tahoe 26 driver follows the same call path. It is evidence about the older AppleUSBAudio architecture only.

## Implication for USB ownership

The old Apple driver opens the control interface first, then opens each streaming interface as it constructs the audio engines. That is consistent with a model where the class driver needs exclusive access to interfaces 2/4/5 during initialisation. It does not establish that a separate user-space process can safely race the driver for interface 6 or use the default control pipe while the class driver is issuing its own control requests.

The proposed interface-6 probe uses `ControlRequestTO(pipeRef: 0)`, which Apple documents as the device's default control pipe. The request is device-recipient and vendor-specific. Although this avoids opening the device interface or audio streaming interfaces, endpoint zero is device-wide: it is not an isolated control channel belonging only to interface 6. The host stack arbitrates control transfers, but we have no evidence that injecting the Mbox request during Apple's initialisation is harmless or that it will be ordered before the class driver's own setup.

Therefore:
- Do not automatically send the request from the current application.
- Do not treat a post-publication response as proof that the timing requirement has been met.
- Do not try to force ordering by resetting/reconfiguring the USB device or terminating `usbaudiod`.
- First capture the passive USB/CoreAudio lifecycle. If the USB service remains stable while CoreAudio adds then removes the device, the failure is in or after class-driver initialisation; if the USB service itself disappears, the handshake may be associated with a device/session transition, but that still needs evidence.

## Current macOS USB stack: the historical path is not the present implementation

The current system evidence points to a different layer. Apple's `usbaudiod` manual page describes it as the system daemon that runs the USB audio driver and handles enumeration, streaming, and control through Core Audio; it first appeared in macOS 15. Apple TN3190 separately confirms that Tahoe 26 no longer publishes the old IOAudioFamily `AppleUSBAudioEngine`, `AppleUSBAudioDevice`, and `AppleUSBAudioStream` registry services. The old source above is therefore a timing model, not a literal description of the current M1/Tahoe driver.

There is a modern user-space API worth understanding, but new sandbox evidence means it should **not** be adopted in the current app without an explicit change to the security model.

Apple's `IOUSBHost` framework supports user-space host drivers. `IOUSBHostInterface.initWithIOService:options:queue:error:interestHandler:` creates an interface user client and establishes exclusive ownership of that specific IOService. The API's inherited `sendDeviceRequest` method can send a device request on endpoint zero. Apple documents that this initializer fails if the corresponding kernel `IOUSBHostInterface` is already open for exclusive access.

However, the Mbox 2 Control app is explicitly App-Sandboxed and already carries:
- `com.apple.security.app-sandbox = true`
- `com.apple.security.device.usb = true`

A recent Apple Developer Forums report for macOS 27 describes `IOUSBHostInterface` failing inside a sandboxed process because the standard USB entitlement's sandbox rule permits legacy `IOUSBDeviceUserClientV2` and `IOUSBInterfaceUserClientV3`, but not `AppleUSBHostFrameworkInterfaceClient`, which is used by `IOUSBHostInterface`. The author reports that a temporary `com.apple.security.temporary-exception.iokit-user-client-class` for `AppleUSBHostFrameworkInterfaceClient` allowed the open. This is a developer report, not an Apple-published support guarantee, but it is directly relevant to our app's sandbox boundary.

For this project, the practical conclusion is:
- **Do not replace the existing IOUSBLib interface-6 path with IOUSBHostInterface in the sandboxed app.**
- The existing code uses `IOUSBInterfaceUserClientV3` / `IOUSBInterfaceInterface500`; that is the legacy user-client family the standard `com.apple.security.device.usb` rule is reported to permit.
- The repository's exact UUIDs match Apple's public `IOUSBLib.h`: `2D9786C6-9EF3-11D4-AD51-000A27052861` is `kIOUSBInterfaceUserClientTypeID`, and `6C0D38C3-B093-4EA7-809B-09FB5DDDAC16` is `kIOUSBInterfaceInterfaceID500`. Apple's header describes the former as the user-client type for an `IOUSBInterface` service and the latter as the `IOUSBInterfaceInterface500` interface. This confirms the bridge is using the legacy IOUSBLib interface-user-client route, not the IOUSBHost framework user client. Header: https://github.com/apple-oss-distributions/IOUSBFamily/blob/main/IOUSBFamily/Headers/IOUSBLib.h
- The earlier ordinary interface-6 open/release test used this IOUSBLib path and succeeded. That is stronger project-specific evidence for keeping it than the untested IOUSBHost alternative.
- Do not add a temporary IOKit user-client exception or disable App Sandbox merely to make IOUSBHost work. That would change the project's security/deployment requirements and needs an explicit decision.
- Do not use `IOUSBHostObjectInitOptions.deviceCapture`, `IOUSBHostDevice`, or any whole-device capture/seize path. Device capture terminates existing drivers and requires special authorization/entitlement or root; it is outside the project constraints.

A temporary compile-only check verified that the SDK exposes the IOUSBHost interface initializer and request method; GitHub Actions run [50440557963](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/50440557963) passed that API-shape check. It did **not** establish sandbox permission, runtime interface ownership, or safe coexistence with `usbaudiod`. After identifying the sandbox concern, the unused request-capable compile stub was removed from the implementation branch rather than leaving a misleading, unlinked hardware-request function in the tools directory. The result is retained here only as historical source-level evidence.

There is a second ownership caveat: an `IOUSBHostInterface` object itself takes exclusive ownership of the interface service. It cannot be opened concurrently with the existing IOUSBLib interface object for the same interface. Treat these as alternative access mechanisms, not as APIs to layer on top of one another.

Both APIs' device-recipient requests still use the same physical default control endpoint. IOUSBHost does not provide a private endpoint-zero channel, nor does it establish ordering against Apple's audio driver's control requests.

Sources:
- Apple `IOUSBHostObject.initWithIOService`: https://developer.apple.com/documentation/iousbhost/iousbhostobject/initwithioservice%3Aoptions%3Aqueue%3Aerror%3Ainteresthandler
- Apple `IOUSBHostInterface`: https://developer.apple.com/documentation/iousbhost/iousbhostinterface
- Apple `IOUSBHostObjectInitOptions.deviceCapture`: https://developer.apple.com/documentation/iousbhost/iousbhostobjectinitoptions/devicecapture
- Apple USB sandbox entitlement: https://developer.apple.com/documentation/bundleresources/entitlements/com.apple.security.device.usb
- Relevant Apple Developer Forums report (developer-observed sandbox rule and workaround; not an Apple support contract): https://developer.apple.com/forums/topics/app-and-system-services/app-and-system-services-core-os?page=2

## Can a user-space helper reliably win the startup race?

The remaining timing problem is not solved merely by starting a helper at login and subscribing to interface-6 arrival.

The public IOKit service model says that when a provider publishes an IOService with `registerService`, matching and probing begin. The kernel's matching process is ordered using driver probe-score properties and matching notifications; a normal app's user-space arrival notification is not a documented pre-match veto or a guarantee that its callback runs before a class driver starts. See Apple's `IOService` documentation/source: https://github.com/apple/darwin-xnu/blob/main/iokit/IOKit/IOService.h

Apple's current USB-audio guidance gives a strong indication of the supported boundary: when a developer needs to prevent Apple's USB Audio class driver from loading so a custom stack can own the device, the documented mechanism is the `InhibitAudioClassDriver` property set on `IOUSBHostDevice` by a DriverKit dext. A custom AudioServerPlugIn without a dext also needs a codeless dext to inhibit the class driver. That is outside this project's chosen no-dext/no-DriverKit constraint. See Apple TN3190: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations

Therefore, do not assume that an always-running user-space helper can reliably send the handshake before `usbaudiod` initialises the audio interfaces. It may be possible to observe interface 6 very early and sometimes issue the request first, but no supported ordering guarantee has been identified. The lifecycle observer should first establish the actual service and CoreAudio event sequence. If the handshake truly must precede class-driver initialisation, the present no-dext architecture has no documented way to reserve that ordering; that limitation may need confirmation from Apple via Feedback Assistant (Developer Technologies & SDKs > USB Audio).

## Recommended next discriminating experiment

The safest next step remains the read-only lifecycle observer, started with the Mbox disconnected and then left running while the Mbox is connected. This can establish whether the device/interface services remain present while CoreAudio appears and disappears. It does not establish the exact internal call sequence, but it tells us whether to focus on USB session loss or CoreAudio/class-driver teardown before considering any control request.

Only after that should we consider a single, explicitly approved handshake experiment. Such a test sends a real vendor-specific USB control request over the shared default control endpoint; it is not a read-only check and may alter device state. No such request has been sent as part of this research.

## Source and version caveat

The source mirror is Apple's historical AppleUSBAudio 273.4.1 code, originally published as open source for older macOS releases. Apple TN3190 says Tahoe 26 no longer publishes the old IOAudioFamily-based AppleUSBAudio IORegistry services. Do not assume this 2010-era source is the implementation running on Tahoe 26; use it to understand the historical sequence and to formulate questions for live lifecycle evidence.

Apple documentation for `ControlRequestTO` confirms that `pipeRef=0` selects the default device control pipe and that the interface must be open for exclusive access: https://developer.apple.com/documentation/iokit/iousbinterfaceinterface182/1558963-controlrequestto
