# Modern macOS USB interface session exclusivity — 25 December 2026

## Finding

Apple's modern USBDriverKit documentation explicitly states that opening an `IOUSBHostInterface` acquires the service's workloop lock and that **only one service at a time may open a session to that interface**:

- https://developer.apple.com/documentation/usbdriverkit/iousbhostinterface/open

The corresponding `IOUSBHostDevice` documentation makes a useful distinction: child interface objects may hold simultaneous sessions, while only one `IOUSBHostDevice` object at a time may open a device-level session:

- https://developer.apple.com/documentation/usbdriverkit/iousbhostdevice/open

The modern `IOUSBHostInterface` API exposes alternate-setting selection as an open option; Apple's documented open contract does not describe a shared-session option:

- https://developer.apple.com/documentation/usbdriverkit/iousbhostinterface

The older IOUSBLib contract is similarly explicit that `USBDeviceOpen` obtains exclusive access to the device and returns `kIOReturnExclusiveAccess` when another task already has it open:

- https://github.com/apple-oss-distributions/IOUSBFamily/blob/main/IOUSBFamily/Headers/IOUSBLib.h

The project has already observed the matching failure mode on the Mbox 2: interfaces 2, 4 and 5 returned `kIOReturnExclusiveAccess` while `usbaudiod` owned them, whereas interface 6 could be opened by the application. A successful ordinary device-level `IOUSBHostDevice` open therefore does **not** establish that the application can also open the audio interfaces.

## What this means for the Mbox 2 plan

1. Do not pursue a second, simultaneous ordinary open of interfaces already held by `usbaudiod` as though it were a supported shared-access path. Apple's documented interface-session contract says it is exclusive.
2. Do not try to turn an ordinary open into a seize/capture operation. That remains outside this project's constraints.
3. Keep the physical-device Core Audio stream-publication investigation as the primary discriminator. The physical Digidesign device already appears in Audio MIDI Setup; the unresolved question is why its stream objects/channel configuration are absent.
4. Keep the app-process USB engine as a viable architecture only if it can obtain interfaces through a legitimate lifecycle in which Apple's existing client releases them, or if a supported firmware/device mode changes the interface matching. Neither has yet been demonstrated.
5. Investigate a cooperative handoff only if a documented Apple API or observable normal lifecycle provides one. Do not infer that stopping, killing, booting out, or seizing Apple's service is acceptable.
6. Treat DriverKit's documented exclusivity as a statement about its interface-session model, not as a recommendation to adopt DriverKit. DriverKit remains the user's last resort and is not selected by this finding.

## Consequence for next tests

The next useful experiment is not another competing interface open. It is the strictly read-only Core Audio comparison between:
- the physical Digidesign Mbox 2 device (already enumerated, currently known to show zero streams/channels); and
- the MboxDIY virtual control device (known to publish two input and two output channels despite failed USB streaming).

The companion app now has a temporary Debug-section action for this comparison. It queries device names, stream IDs by scope, and stream directions only. It does not start an audio device, create an IOProc, change Core Audio settings, open USB interfaces, or send USB requests. The standalone C++ inventory adds stream ownership, stream configuration/channel counts, stream formats, and per-stream identity.

## Status

- Confirmed: Apple documents exclusive per-interface sessions for modern USBDriverKit's `IOUSBHostInterface::Open`.
- Confirmed: the older IOUSBLib `USBDeviceOpen` contract is exclusive.
- Consistent with project evidence: the Mbox 2's interfaces 2/4/5 fail ordinary open with `kIOReturnExclusiveAccess` while `usbaudiod` owns them.
- Not established: a supported cooperative release/handoff from `usbaudiod`; whether the missing physical Core Audio streams are caused by firmware readiness, Apple's USB-audio matching, or another device-specific condition.
- No hardware was accessed for this research.
