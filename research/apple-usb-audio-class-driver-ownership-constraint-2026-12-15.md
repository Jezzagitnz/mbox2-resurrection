# Apple USB-audio class-driver ownership constraint — 15 December 2026

## Executive finding

Apple's current USB-audio design guidance explicitly says that an AudioServerPlugIn alone cannot prevent Apple's built-in USB Audio class driver from loading for a custom USB audio device.

Apple's TN3190, "USB audio device design considerations", documents the `InhibitAudioClassDriver` property on the `IOUSBHostDevice` service. It says:

- A DriverKit driver extension (dext) can inhibit the Apple USB Audio class driver through standard driver matching.
- If the custom driver is an AudioServerPlugIn with no dext, the developer must provide and install a **codeless dext** to inhibit the Apple USB audio driver.
- Setting `InhibitAudioClassDriver = true` prevents the Apple USB Audio driver from loading or providing audio services for that device.

Primary Apple reference:
https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations

This is directly relevant to the Mbox 2 architecture. The current plan is an ordinary user-space USB process plus AudioServerPlugIn, with no DriverKit extension, no kext, no SIP/Startup Security changes, and no forced interface capture. Apple's documented mechanism for preventing the class driver from taking the device is therefore outside the currently accepted architecture.

## What this does and does not prove

It establishes that Apple's documented deployment path for a custom AudioServerPlugIn handling a USB-audio device includes a codeless dext when the built-in USB Audio class driver must be inhibited.

It does **not**, by itself, prove that every AudioServerPlugIn must always inhibit the class driver, nor that a plug-in cannot coexist with a class-driver-owned device for unrelated purposes. The Mbox 2 case is more specific: the original engine needs exclusive ordinary opens of interfaces 2, 4 and 5, while historical IORegistry evidence shows `usbaudiod` as `UsbExclusiveOwner` on those interfaces.

No Apple-documented cooperative API was identified in the reviewed material that asks `usbaudiod` to release selected interfaces while leaving the device enumerated and avoiding forced capture, reset or re-enumeration.

## Device capture is not an acceptable substitute

Apple's IOUSBHost documentation describes `IOUSBHostObjectInitOptionsDeviceCapture` as an option to capture the device and terminate existing drivers and clients.

Apple documents that this option:
- requires either the `com.apple.vm.device-access` entitlement together with an `IOServiceAuthorize`-authorized `IOUSBHostDevice`, or root privileges;
- terminates all clients and drivers of the device and its associated interface clients, including the caller;
- resets the device when the captured `IOUSBHostDevice` is destroyed, after which interface services register again for matching.

Primary Apple reference:
https://developer.apple.com/documentation/iousbhost/iousbhostobjectinitoptions/devicecapture

This is explicitly excluded. It is a device-capture/termination/reset mechanism, not a cooperative interface-release mechanism, and it conflicts with the project's no-eviction/no-reset constraints.

## Mbox 2-specific consequence

The standard Mbox 2 default engine requires interfaces 2 (playback), 4 (capture) and 5 (capture). The 19 November 2026 IORegistry capture recorded `UsbExclusiveOwner = "pid 84971, usbaudiod"` on interfaces 1–5. That evidence is historical and must be refreshed read-only when the Mac is available.

If a fresh capture still identifies `usbaudiod` as exclusive owner of any required interface, the existing ordinary IOUSBLib open path cannot be assumed to work. The project must stop at that boundary. It must not use:
- `USBInterfaceOpenSeize` or `USBDeviceOpenSeize`;
- `IOUSBHostObjectInitOptionsDeviceCapture`;
- process termination or forced service termination;
- USB reset, re-enumeration or configuration changes as an ownership workaround;
- SIP, Startup Security or other system-security changes.


## macOS Tahoe 26 compatibility note

The same TN3190 page also says that beginning with macOS Tahoe 26, Apple no longer publishes the deprecated IOAudioFamily kernel services `AppleUSBAudioEngine`, `AppleUSBAudioDevice` and `AppleUSBAudioStream`. Applications that depended on those services or their IORegistry properties need updating.

This is a separate compatibility issue from the USB interface ownership question. It does not say that USB interface ownership disappears, nor does it establish that `usbaudiod` releases interfaces 2/4/5. The project's `UsbExclusiveOwner` observation is on the USB interface service and should be refreshed/read as its own property; do not substitute assumptions based on the older IOAudioFamily service tree.

TN3190 revision history says it was first published 7 October 2025 and obsoletes TN2274. The current Apple guidance should therefore be treated as the authoritative deployment reference for the current macOS generation, while the historical November IORegistry capture remains time- and OS-version-specific evidence.

## Current decision

The no-DriverKit/no-dext user-space architecture remains the user's chosen constraint. This note does not reopen DriverKit or recommend installing a codeless dext.

The next work is documentation/source review only: determine whether any supported, cooperative macOS mechanism exists for `usbaudiod` to release the three Mbox audio interfaces without device capture or security-policy changes. If no such mechanism exists, report the architecture as blocked on this macOS/device combination rather than quietly changing the security model.

No hardware was accessed, no USB request was sent, no interface was opened, and no driver or system setting was changed for this note.
