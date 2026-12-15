# Cooperative release of Mbox 2 USB interfaces — feasibility finding (15 December 2026)

## Question

Can the Mbox 2 user-space engine ask Apple's `usbaudiod` to release interfaces 2, 4 and 5, while leaving the system audio service running, without using a seize operation, a driver extension, or a device reset?

## Finding

No supported third-party user-space API for that cooperative hand-off is documented in the Apple interfaces reviewed.

The ordinary IOUSBLib `USBInterfaceOpen()` path is exclusive. Apple's IOUSBFamily header describes it as establishing an exclusive link and returns `kIOReturnExclusiveAccess` if another task already has the interface open. `USBInterfaceClose()` releases the caller's own session; it is not a command to close another process's session.

The separate `USBInterfaceOpenSeize()` API asks the current holder to close its session before the caller proceeds. That is not a guaranteed hand-off and is explicitly prohibited for this project. The equivalent device-level seize path is also prohibited.

Apple's newer USBDriverKit documentation independently says only one service at a time may open an `IOUSBHostInterface` session. This is useful corroboration of the exclusive-session model, not a proposal to change this project to DriverKit.

## Apple-supported ways to prevent the class driver from claiming the device

Apple's TN3190 documents `InhibitAudioClassDriver`, but says that a custom AudioServerPlugIn without a dext must provide and install a codeless dext to set this property. The property is attached to the IOUSBHostDevice service and prevents Apple's USB Audio class driver from loading/providing audio services for the device.

That is a driver-matching/inhibition mechanism, not a runtime request for an already-running `usbaudiod` client to release selected interfaces. It also requires the dext route this project has deliberately parked and does not want to pursue.

Apple's IOUSBHost device-capture option is not a cooperative alternative: its documentation says it terminates existing drivers and clients, including associated interface clients, and resets/re-registers the device when the capture object is destroyed. That is excluded.

## Consequence for the current Mbox 2 architecture

The historical 19 November IORegistry capture recorded `UsbExclusiveOwner = "pid 84971, usbaudiod"` on interfaces 1–5. The standard Mbox 2 default engine needs interfaces 2, 4 and 5. This makes the historical ownership evidence a material blocker, but it is not proof that the same owner is still present today.

When the Mac is available, the next step remains read-only: refresh `UsbExclusiveOwner` for interfaces 2, 4 and 5. If `usbaudiod` still owns any required interface, stop. Do not attempt an ordinary open, seize, service termination, reset, or USB request.

If ownership has changed, the ordinary open path can be evaluated separately, with explicit user approval before any interface-open probe. Absence of the owner property alone is not proof that open will succeed.

## What this does and does not establish

Established from the reviewed public API documentation:

- Ordinary IOUSBLib interface open is exclusive.
- Closing a session releases the caller's own session.
- Seize is a distinct request to the current holder to close; it is not the permitted solution here.
- Apple documents class-driver inhibition through a codeless dext for an AudioServerPlugIn-only custom driver.
- Device capture terminates existing clients/drivers and resets/re-registers the device.

Not established:

- Whether current macOS on the development Mac still reports `usbaudiod` as owner of the three required Mbox 2 interfaces.
- Whether there is an undocumented or private Apple-only mechanism used internally by `usbaudiod`. We will not depend on private APIs or reverse-engineer service-control messages as a proposed solution.
- Whether a future macOS release changes the matching/ownership behavior.

## Decision

There is no presently documented, policy-compliant cooperative release path to build against. The architecture is conditionally blocked if the fresh owner check confirms `usbaudiod` still holds interfaces 2, 4 or 5. This is a real feasibility gate, not a reason to fall back to seize, DriverKit/dext, reduced security, or service disruption.

Research only. No device was opened, no USB request was sent, and no service or security setting was changed.

## Primary references

- Apple IOUSBLib / IOUSBFamily header: https://github.com/apple-oss-distributions/IOUSBFamily/blob/main/IOUSBFamily/Headers/IOUSBLib.h
- Apple USBDriverKit IOUSBHostInterface::Open: https://developer.apple.com/documentation/usbdriverkit/iousbhostinterface/open
- Apple TN3190, USB audio device design considerations: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations
- Apple IOUSBHost device capture option: https://developer.apple.com/documentation/iousbhost/iousbhostobjectinitoptions/devicecapture
