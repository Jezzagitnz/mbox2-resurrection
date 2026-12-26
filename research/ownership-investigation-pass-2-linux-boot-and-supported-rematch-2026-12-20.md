# Mbox 2 ownership investigation — pass 2

Date: 2026-12-20  
Branch: `design/mbox2-integrated-replacement`  
Scope: interface-6 endpoint-zero probes, Linux Mbox 2 boot sequence, and supported macOS re-match options.

## Executive finding

The Linux driver provides a materially stronger model than a lone firmware-ready query. It performs a boot-status poll, re-reads the device descriptor, resets the active USB configuration, performs a short endpoint-control setup sequence, and only then allows ALSA device/card registration to continue.

The important ordering is that Linux calls `snd_usb_apply_boot_quirk()` inside `usb_audio_probe()` before it registers the ALSA card and creates the audio streams. The boot sequence therefore runs before the audio driver has completed its ownership and stream setup.

That ordering is likely central to our macOS problem: the Apple USB audio service has already matched and owns the audio interfaces before our userspace diagnostic can initialise the Mbox.

## Separate status-request forms

Do not conflate these two requests. Both use vendor request `0x85`, but their parameters and response semantics differ.

| Form | bmRequestType | bRequest | wValue | wIndex | wLength | Known interpretation |
|---|---:|---:|---:|---:|---:|---|
| Original Mac driver | `0xC0` | `0x85` | `1` | `1` | `1` | The original Mac routine treats byte `0x01` as a retry condition. It is not proof of ready. |
| Linux ALSA boot status | `0xC0` | `0x85` | `1` | `0` | `18` | Linux defines first byte `0x01` as BOOT_LOADING and `0x02` as BOOT_READY. |

The Linux routine waits 500 ms between reads and tries up to ten times. The new app diagnostic intentionally performs **one** read only; it never polls automatically.

## Linux sequence observed in source

The current Linux source implements the following sequence:

1. Check that the active configuration descriptor length is 646 bytes.
2. Poll the Linux form of the boot-status request (`0xC0/0x85`, `wIndex=0`, 18-byte reply) until the first byte is `0x02`, or stop after ten attempts.
3. Re-read the USB device descriptor.
4. Call `usb_reset_configuration(dev)`.
5. Run `mbox2_setup_48_24_magic()`, which sends four endpoint-recipient control requests using endpoint indexes `0x0085`, `0x0086`, and `0x0003`, with three-byte data phases and `wValue=0x0100`.
6. Return success so the ALSA probe can continue registering the card and creating streams.

The source comments describe the setup helper as the 48 kHz / 24-bit setup. The exact semantics of each of its four low-level transfers still need careful interpretation; this report records their observed fields rather than assuming every transfer is a sample-rate write.

Linux's own USB-core documentation describes `usb_reset_configuration()` as a lightweight reset: it sends `SET_CONFIGURATION` for the current configuration, resets alternate settings to zero and clears endpoint state, but preserves USB-core driver bindings. It also warns against using this on composite devices because it affects every interface. The Mbox Linux quirk runs during `usb_audio_probe()`, before ALSA has completed registering its card and streams, which is why that timing matters. This Linux operation is not equivalent to Apple's `SetConfiguration`, which destroys and recreates interface objects.

The Mbox 2 Linux quirk table defines 24-bit, 48 kHz playback on interface 2 and capture on interface 4. It ignores interface 5 and treats interface 6 as MIDI. It is therefore useful evidence for the boot sequence and 24-bit audio operation, but it is **not** a complete reference for our desired four-input implementation.

## What macOS publicly allows

Apple documents a public `IOUSBHostDevice.configureWithValue:matchInterfaces:error:` API in the IOUSBHost framework (available on macOS 10.15 and later). Its `matchInterfaces` argument controls whether the newly configured interfaces register for matching.

Apple's DriverKit documentation for `IOUSBHostDevice.SetConfiguration` states that setting a configuration terminates previously configured child interfaces and sends the USB `SET_CONFIGURATION` request. Apple's older IOUSBLib header is even more explicit: `IOUSBDeviceInterface.SetConfiguration` destroys existing `IOUSBInterface` objects attached to the device and instantiates new interface objects for the selected configuration.

This is a supported, system-managed configuration transition, not the same operation as capturing/seizing the device. But it is **not** a non-displacing reset: the existing child interface objects are torn down. The `matchInterfaces` option controls whether the new interface objects are registered for driver matching; it does not preserve the old interface objects.

Apple documents `IOUSBHostDevice.reset()` as more disruptive still: it terminates the device and all child services, attempts re-enumeration, and creates a new service object if successful.

The separate `deviceCapture` option explicitly terminates existing drivers and clients. That remains excluded from our design.

Apple also documents that a device-level IOUSBHost session can coexist with child interface sessions, although only one device-level session may be open at a time. This makes a controlled configuration change worth investigating while the audio interfaces are currently attached, but it does **not** promise that every device or driver combination will permit it.

The existing app target is sandboxed and already declares `com.apple.security.device.usb`. That is useful baseline access for ordinary USB work, but it does not grant the separate `deviceCapture` privilege and does not prove that a device-level configuration change will succeed while this particular audio service is attached.

### Why ordinary notifications do not refresh the Apple audio driver

Apple's `IOServiceAddMatchingNotification` API finds registered services and installs notifications for services that are subsequently published, matched, or terminated. It is an observation mechanism, not a command to rerun matching on an existing service.

`IORegistryEntrySetCFProperty` is documented as a generic property-setting mechanism, but Apple explicitly says setting registry properties is not generally supported and that each object's implementation interprets them. It is not a supported way to ask `usbaudiod` to rebuild its audio streams.

Likewise, Core Audio's `AudioServerPlugInHostInterface.PropertiesChanged` is only for changes that do not affect a device's I/O or structure. Apple's `RequestDeviceConfigurationChange` is a host handshake for a configuration change requested by the AudioServerPlugIn that owns that device; it is not a way for an unrelated app to force Apple's USB audio driver to re-probe its hardware.

The kernel `IOService::registerService` method can start service matching, but it is a kernel service method, not a general user-space re-match API for another driver's existing service.

This leaves a supported device configuration transition as the only concrete public re-match mechanism found so far.

## Consequence for the ownership strategy

There are now three distinct paths:

### A. Pure cooperative endpoint-zero probe

Use the already-open interface-6 handle to read device-recipient status without opening interfaces 2, 4, or 5. This is the least disruptive path and is now represented in the diagnostic app.

A positive Linux status reply (`0x02`) would establish that the firmware reports ready. It would not, by itself, make `usbaudiod` rebuild its stream list.

### B. Supported configuration reset and re-match

If the status probe confirms readiness but CoreAudio still has no streams, the next candidate is an explicit same-configuration operation through `IOUSBHostDevice.configureWithValue`, with interface matching enabled.

This is not a driver seizure, but it is still disruptive: Apple's configuration API tears down the existing child interface objects and creates new ones. With interface matching enabled, Apple's driver can attach to the new objects; with matching disabled, the new objects are not immediately matched. CoreAudio may briefly lose the device before it reappears.

This path is therefore a **controlled teardown and re-match**, not simultaneous sharing and not equivalent to Linux's binding-preserving reset. It must remain a separately confirmed hardware operation. No such operation has been run.

There is also a sequencing question. Linux sends its endpoint setup requests after resetting the configuration but before ALSA finishes registering the audio card. Apple's `configureWithValue(..., matchInterfaces: true)` immediately asks the system to match the interfaces. We do not yet know whether Apple's driver will initialise the device correctly at that point, or whether the extra Linux endpoint requests are needed before matching. A safe test should first observe what a plain re-match does; do not blindly replay the four Linux transfers.

### Sandbox constraint discovered: modern IOUSBHost clients may be blocked

The app target is App-Sandboxed and has `com.apple.security.device.usb=true`. Apple documents this entitlement as allowing USB-device access through USB device access APIs. However, an Apple Developer Forums report on macOS 27 describes a specific limitation: the sandbox rule for this entitlement allows the legacy `IOUSBDeviceUserClientV2` and `IOUSBInterfaceUserClientV3` classes, but not the modern `AppleUSBHostFrameworkDeviceClient` / `AppleUSBHostFrameworkInterfaceClient` classes used by `IOUSBHostDevice` and `IOUSBHostInterface`. In that report, an ordinary unsandboxed process could open the same host-framework interface, while the sandboxed process received `kIOReturnInternalError`; the author needed a temporary IOKit user-client exception.

This is a developer-forum report rather than a published Apple API contract, so it is a risk to validate, not an absolute guarantee for every OS build. It does mean the newly added `Check Ordinary IOUSBHostDevice Access` button is ambiguous: failure may be caused by the app sandbox rather than an existing exclusive USB owner. The existing **Test Device Open / Close** diagnostic is an important comparison because it uses the legacy IOUSBLib `IOUSBDeviceInterface182` path, which is the user-client family explicitly allowed by `com.apple.security.device.usb`.

For the actual streaming interfaces, there is a promising way to avoid the modern host-framework client classes altogether. Apple's open-source `IOUSBLib.h` defines `IOUSBInterfaceInterface500` with `ReadIsochPipeAsync` and `WriteIsochPipeAsync`, and newer interface versions also expose low-latency isochronous methods. These APIs operate on an ordinary opened interface and use `IOUSBIsocFrame` frame lists. The existing project already creates `IOUSBInterfaceInterface500` objects and opens them through IOUSBLib. Its bridge currently implements bulk pipe transfers and endpoint inspection, but not isochronous streaming yet.

This gives a coherent candidate architecture for the sandboxed app: use legacy IOUSBLib for device/interface objects and isochronous transfers, while treating the modern `IOUSBHostDevice` probe as a separate diagnostic whose failure cannot be interpreted as proof of an ownership conflict. The remaining hard part is still acquiring interfaces 2, 4 and 5 after a controlled configuration transition without letting `usbaudiod` automatically reattach.

### B2. Controlled handoff to our own user-space USB client

There is a more useful variant than immediately handing the new interfaces back to `usbaudiod`.

The public IOUSBHost API lets a client call `configureWithValue(1, matchInterfaces: false)`. Apple documents the flag as controlling whether the new interfaces register for driver matching. In principle, this permits the following supported user-space handoff:

1. Open an ordinary `IOUSBHostDevice` client using `IOUSBHostObjectInitOptionsNone` — not `deviceCapture`.
2. Send the one-shot boot-status request and, if justified by the result, perform the documented configuration operation with interface matching disabled.
3. Enumerate the newly created interface objects through the existing IOUSBLib device-interface iterator already implemented in this project.
4. Open interfaces 2, 4, and 5 directly from the app, using the existing `findAndOpenAudioInterfaces()` path.
5. Keep the device-level IOUSBHost client alive while the app owns the interfaces; when finished, close the app's interfaces and call `configureWithValue(1, matchInterfaces: true)` to return the device to normal driver matching.

This is **not simultaneous sharing**: the configuration change tears down the old interface services, including the ones currently used by `usbaudiod`. The difference is that the app does not request device capture or seize an interface; it asks the system to configure the device without automatically matching the replacement interfaces, then attempts to open those interfaces as an ordinary user-space client. If successful, this gives the replacement driver a route to the isochronous endpoints without a DriverKit extension or a SIP-disabled kernel extension.

The ordinary IOUSBHost framework is explicitly intended for user-space drivers that access custom and non-class-compliant USB devices. Its `IOUSBHostInterface` can create endpoint pipes, and `IOUSBHostPipe` supports isochronous transfers. If the app can obtain the interface objects after a controlled handoff, this is sufficient API surface for a userspace audio transport; it does not inherently require a USBDriverKit extension.

Before attempting configuration changes, the app now includes a third, read-only diagnostic: create an `IOUSBHostDevice` object with `IOUSBHostObjectInitOptions(rawValue: 0)` (options none), then immediately call `destroy()`. It does not send a USB request or change configuration. Apple documents that the initializer fails if the underlying kernel device is already open for exclusive access, and that a device-level session can coexist with child interface sessions. The result will tell us whether a normal parent-device client can be opened while the audio interfaces are attached.

Several points still need verification before calling this a solution:

- Whether the app can create an ordinary `IOUSBHostDevice` object with options none while `usbaudiod` has its child interfaces open. Apple says device and child-interface sessions can coexist, but the App Sandbox may independently block the modern framework client class; compare its result with the existing legacy `USBDeviceOpen` diagnostic.
- Whether the legacy `IOUSBDeviceInterface.CreateInterfaceIterator` sees the newly created child interface objects when `matchInterfaces=false`, and whether legacy `IOUSBInterfaceInterface500` can open them.
- Whether `USBInterfaceOpen` succeeds on the replacement interfaces and the interface descriptors/alternate settings remain usable.
- Whether the original Mbox firmware requires the Linux endpoint-control setup sequence between configuration and interface open.
- Whether the restore step with `matchInterfaces=true` reliably returns ownership to `usbaudiod`.

The original Mavericks driver sequence — `UsbSetConfiguration(1, false)`, followed by explicit interface rematching for 0 and 6 — is now a stronger clue than a generic sequence match. Apple's IOUSBFamily header declares the underlying kernel method as `IOUSBDevice::SetConfiguration(forClient, configValue, startInterfaceMatching=true)`. The legacy driver wrapper has the matching two-argument signature `UsbSetConfiguration(unsigned char, bool)`, and its call site passes `(1, false)`. The subsequent `UsbRematchInterface(0)` and `UsbRematchInterface(6)` routines use `IOService::registerService(2)` to selectively register those interface objects.

The most likely interpretation is that the wrapper forwards its Boolean to `startInterfaceMatching`: it changes to configuration 1 with automatic interface matching disabled, then explicitly re-registers only interfaces 0 and 6. This matches the purpose of Apple's modern `configureWithValue(1, matchInterfaces: false)` API almost exactly. The wrapper's own instructions at `0x5118` have not yet been preserved in the text disassembly set, so the argument forwarding is not yet proven instruction by instruction. The combination of the matching method signature, the kernel API signature, and the immediately following selective rematch calls makes this a high-confidence interpretation, not a certainty.


The current diagnostic app does **not** perform this handoff. Adding it would introduce a separate, explicitly confirmed hardware operation because it resets the active configuration and terminates existing interface services. No such operation has been run.

### Why the legacy configuration API is not enough by itself

The legacy `IOUSBDeviceInterface.SetConfiguration` method is available through IOUSBLib and the existing sandbox entitlement, but its public interface takes only the configuration value. Apple's `IOUSBLib.h` explicitly says it destroys the existing interface objects and instantiates new ones; it exposes no `matchInterfaces=false` option. The lower-level kernel `IOUSBDevice::SetConfiguration` has a `startInterfaceMatching` Boolean, but that parameter is not present in the public user-space IOUSBLib interface.

Consequently, the exact controlled handoff candidate still depends on the modern IOUSBHost device API's `configureWithValue(1, matchInterfaces: false)`. The sandbox limitation is material. A non-sandboxed, ordinary-user diagnostic is now being built separately to determine whether an `IOUSBHostDevice` client can be created while the Mbox is attached to Apple's audio driver. It refuses to run as root and does not send requests or change configuration. This is only a parent-session access test; a successful result would justify designing a separate, explicitly approved configuration-change experiment, not running one automatically.

### Legacy IOUSBLib isochronous audio transport

The Apple-published `IOUSBFamily/Headers/IOUSBLib.h` source defines `IOUSBInterfaceInterface500` with `ReadIsochPipeAsync` and `WriteIsochPipeAsync`. The API accepts a pipe reference, frame start, frame count, and an `IOUSBIsocFrame` list. Later interface versions add low-latency isochronous methods and bus microframe timing.

This means the project's existing legacy interface-client family has the required primitive for the Mbox's isochronous playback and capture endpoints. `IOUSBInterfaceInterface500` exposes ordinary asynchronous isochronous reads/writes; `IOUSBInterfaceInterface550` adds low-latency isochronous calls and microframe timing. The current bridge obtains interface version 500, and does not yet wrap either isochronous transfer family; it currently wraps bulk reads/writes and control requests. The isochronous path still needs a proper asynchronous event source, frame scheduling, buffer lifetime management, cancellation, and format/packet validation.

There is a compatibility trade-off: Apple's `IOUSBInterface` kernel class is deprecated in favour of `IOUSBHostInterface`, even though the IOUSBLib interface structures remain present in Apple's open-source header. The legacy route is attractive because it uses the client class permitted by the app's existing USB sandbox entitlement and exposes the required transfer primitives, but it should be treated as a compatibility strategy whose continued availability must be checked against the target macOS SDK, not as Apple's preferred long-term USB framework.

### C. Device reset / capture

A full `IOUSBHostDevice.reset()` or `deviceCapture` is more disruptive and is not the preferred route. Device capture explicitly terminates other drivers and clients and remains out of bounds.

## Standalone non-root IOUSBHost access probe

Added `tools/mbox2-io-usb-host-access-probe.swift` and its README. The standalone probe is compiled without App Sandbox, refuses to run as root, locates the standard Mbox 2 `IOUSBHostDevice` service, creates an ordinary options-none `IOUSBHostDevice` client, and immediately destroys it. It does not issue USB requests, reconfigure the device, or open any interfaces.

The GitHub Actions workflow now has a separate Apple Silicon build-and-artifact job. It completed successfully on commit `930cc7bbe6489fc38dea5d21d940d87a31c839fe`; the binary compiled, was ad-hoc signed, and was uploaded as artifact `mbox2-io-usb-host-access-probe-macos-arm64` (artifact ID `17328392352`, run [50534557054](https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/50534557054)). CI proves compilation and ad-hoc signing only; it cannot establish the result on the user's Mac. A successful hardware run would show that a normal unprivileged process can create the parent-device client. A failure must be interpreted from its error code and is not automatically evidence of an exclusive owner.

## Diagnostic app changes on this branch

The existing **mBox 2 Control** app now has a dedicated Interface-6 Handshake Probe panel with three separately confirmed actions:

- **Test Original Mac One-Byte Handshake** — one request using `wIndex=1`, `wLength=1`.
- **Read Linux 18-Byte Boot Status** — one read-only request using `wIndex=0`, `wLength=18`; it displays all returned bytes and identifies Linux's `0x01` / `0x02` status values.
- **Check Ordinary IOUSBHostDevice Access** — opens and immediately closes an ordinary parent-device session with options none; it does not send a USB request or change device state.

The two status probes use `Mbox2InterfaceControlRequestTO500` through the already-open interface-6 handle and pipe zero. They do not open audio interfaces 2/4/5, poll, reset, or reconfigure the Mbox. The third probe opens and immediately destroys a normal `IOUSBHostDevice` object with options none; it does not send a USB request or change device state. All three controls require interface 6 to be initialised first and show a confirmation warning.

No USB request or configuration change has been performed on the physical Mbox as part of this work.

## Next steps

1. The integrated app's Objective-C bridge compiled with warnings treated as errors; Swift service, model, and view sources parsed; and the service/model type-check passed. The type-check emits non-Sendable capture warnings but exits successfully. The workflow does not build a packaged `.app` or type-check the SwiftUI view against the full project. The separate standalone Apple Silicon probe compiled, passed ad-hoc signature verification, and was uploaded as a GitHub Actions artifact.
2. When the user is ready and explicitly approves a hardware test, run the one-shot Linux status read first, then the one-shot original Mac request as a separate test.
3. Record the full 18-byte response, transfer status, transferred length, elapsed time, and CoreAudio state before and after.
4. If boot status is ready but no streams appear, design a separately confirmed `IOUSBHostDevice.configureWithValue` same-configuration re-match experiment. Do not combine it with the status probes.
5. Only after observing the result should we decide whether the four Linux endpoint-control transfers need separate investigation.

## Pass-2 viability verdict

**Partially viable; a credible sandbox-compatible user-space handoff has emerged, but ownership transfer remains untested.**

- The interface-6 endpoint-zero path remains viable for non-disruptive status testing, and the app now distinguishes the Mac and Linux status protocols.
- Apple's public configuration API creates a possible no-DriverKit, no-device-capture handoff: reconfigure, suppress automatic driver matching, and let our app open the replacement interfaces itself. The original Mavericks driver very likely used the same pattern: `UsbSetConfiguration(1, false)` followed by explicit re-registration of interfaces 0 and 6. For the sandboxed app, the more compatible candidate is the existing legacy IOUSBLib interface client, which also exposes asynchronous isochronous transfer methods; modern IOUSBHost framework clients may be denied by the sandbox.
- This is still disruptive to the current child interface services; it is not simultaneous sharing. It also depends on interface enumeration and ordinary open succeeding after the configuration change, neither of which has been tested.
- Linux's binding-preserving reset cannot be copied directly to macOS, but the Apple API's matching flag may provide a user-space ownership-transfer path that avoids `deviceCapture`, `deviceSeize`, DEXT, and SIP changes.

The pure no-reset/no-displacement path remains unproven. The new user-space handoff is the strongest candidate for a practical replacement driver, but it must be tested as a separate, explicitly approved hardware operation before we claim the ownership problem is solved.
