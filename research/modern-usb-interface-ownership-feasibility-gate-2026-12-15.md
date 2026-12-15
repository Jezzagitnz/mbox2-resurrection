# Modern USB-interface ownership feasibility gate — 15 December 2026

## Executive finding

The original driver uses a normal, non-seizing interface open. It is nevertheless an exclusive interface session.

The open-source IOUSBFamily implementation confirms that ordinary `open(false)` still calls the provider with `kUSBOptionBitOpenExclusivelyMask`. Passing `seize=true` adds `kIOServiceSeize`; that is the separate force-close path. This project permits only the ordinary path and will not seize.

Source:
https://github.com/opensource-apple/IOUSBFamily/blob/master/IOUSBUserClient/Classes/IOUSBInterfaceUserClient.cpp

## Direct owner evidence already captured

Matt Housley's reply to the project's question about his open path specifically recommends inspecting the `UsbExclusiveOwner` property on `IOUSBHostInterface` registry entries. He states that it names the current open owner:
https://github.com/Matt-Housley/eleven-rack-driver/issues/2#issuecomment-7697458821

The user's 19 November 2026 Mbox 2 IORegistry capture already recorded:

- interfaces 1–5: `UsbExclusiveOwner = "pid 84971, usbaudiod"`;
- interface 6: no `UsbExclusiveOwner` property shown;
- PID 84971 resolved to Apple's `usbaudiod` process.

This is direct evidence that, at the time of that capture, Apple's audio service held the exclusive owner state for interfaces 2, 4 and 5 required by the standard Mbox 2 default engine. It is not merely evidence that the service matched those interfaces.

The capture is historical, so the PID and ownership must not be assumed to remain unchanged. When the Mac is next available, a fresh read of the property is the first and preferred check. If it again names `usbaudiod` on a required interface, stop there; do not try to open it.

The user also previously confirmed that interface 6 (vendor-specific) had no owner property in the capture and that ordinary access to interface 6 succeeded, after which the interface object was immediately released. That completed the interface-6 discovery/access milestone; it does not establish availability of audio interfaces 2/4/5.

## Consequence for interfaces 2, 4 and 5

The standard default Mbox 2 engine requires:
- interface 2 (AsyncWrite playback plus feedback);
- interface 4 (AdaptiveRead capture);
- interface 5 (AdaptiveRead capture).

Interface 3 is disabled in the standard default Internal-clock mode.

If a fresh `UsbExclusiveOwner` read names `usbaudiod` on any required interface, the current user-space architecture cannot claim that interface through ordinary exclusive open while that owner remains. The implementation must stop and report the ownership conflict. It must not:
- retry with `kIOServiceSeize`;
- use `USBDeviceOpenSeize` or equivalent;
- stop/kill `usbaudiod`;
- change SIP, Startup Security or system extensions;
- reset or re-enumerate the device as an ownership workaround.

## API distinction

Apple's USBDriverKit `IOUSBHostInterface::Open` documentation states that only one service at a time may open a session to the interface. This is a separate API reference, not permission to switch this project back to DriverKit.

Reference:
https://developer.apple.com/documentation/usbdriverkit/iousbhostinterface/open

The existing Mbox 2 diagnostic app uses `IOUSBInterfaceInterface500` / `USBInterfaceOpen`, not the DriverKit API.

## Decision procedure when the Mac is available

1. Read `UsbExclusiveOwner` from the current IORegistry entries for interfaces 2, 4 and 5. This is read-only and does not open the interfaces.
2. If any required interface names `usbaudiod`, stop. Do not attempt an open or any USB request.
3. If the property is absent, record that fact; absence alone does not prove an ordinary open will succeed.
4. Only if still necessary, and only after the user separately approves, consider a one-interface ordinary open/immediate-close probe. No requests, alternate-setting changes or configuration changes are part of this test.
5. If ordinary open returns `kIOReturnExclusiveAccess`, stop. No seize, no system-driver eviction, no reset or re-enumeration.

The existing `initialiseAudioInterfaces()` routine is not suitable as a one-shot test because it can retain successful interface handles while reporting failures. Any future probe must guarantee close/release on every path.

## Safety and current status

Research only. No new USB interface was opened, no USB request was sent, and no system driver or security setting was changed for these notes. The historical owner evidence is recorded; a fresh read is required only to know whether that state still holds today.
