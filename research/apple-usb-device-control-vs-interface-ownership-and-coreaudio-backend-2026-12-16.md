# Apple USB ownership: device-control plane versus audio-interface plane

Date: 16 December 2026

## Executive result

The ownership problem is not one indivisible lock. Apple's legacy IOUSBLib exposes separate device-level and interface-level sessions:

- `USBDeviceOpen()` opens the `IOUSBDevice` for exclusive access. `DeviceRequest()` sends a request on the default control pipe (endpoint zero) and requires the device session to be open.
- `USBInterfaceOpen()` opens an individual `IOUSBInterface` for exclusive access. The API documentation says the interface must be open before transfers to/from its pipes can be performed.
- `USBInterfaceOpenSeize()` and `USBDeviceOpenSeize()` are distinct force-close/seize paths and remain prohibited for this project.

Apple's published IOUSBLib header documents these operations separately:
https://github.com/apple-oss-distributions/IOUSBFamily/blob/main/IOUSBFamily/Headers/IOUSBLib.h

The public header does **not** establish that a user process can always open the device object while Apple's `usbaudiod` owns child interfaces. That must be observed on the actual Mbox and OS. Nor does successful device-level open establish permission to use interfaces 2, 4 or 5.

## Why this matters for Mbox 2

The original Mbox 2 driver has a device-level control-request path (the legacy firmware poll) as well as interface-level operations for stream setup and isochronous transfers. The standard audio engine requires interfaces 2, 4 and 5. The historical IORegistry capture showed `usbaudiod` as `UsbExclusiveOwner` on interfaces 1–5.

This suggests two independent questions:

1. Can an ordinary, non-seizing `USBDeviceOpen()` session be acquired while `usbaudiod` owns the audio interfaces?
2. If so, is there a safe, documented, non-disruptive device-level request that can be used without changing configuration, alternate settings, or the state of interfaces owned by `usbaudiod`?

A positive answer to (1) does not answer (2), and neither answer grants access to isochronous audio pipes.

## Candidate architecture A: Apple USB Audio as the backend

If, after the device is correctly initialised, Apple's class driver publishes usable input/output streams and Core Audio exposes them as a normal hardware device, a separate user-space bridge could potentially use Core Audio's public device I/O APIs rather than opening the Mbox's USB audio interfaces itself.

A virtual AudioServerPlugIn could then expose the project-facing device while a user-space service exchanges PCM with the Apple-managed Core Audio device. This is only a conditional architecture, not yet a proven implementation. It depends on the Mbox appearing with usable formats and channels, which prior inventory did not show. It also requires careful process/lifecycle and real-time design.

Apple's TN3190 is explicit that an AudioServerPlugIn without a dext needs a codeless dext to inhibit Apple's USB Audio class driver. That constraint applies when the custom plug-in wants to replace/inhibit the class driver. The proposed bridge is deliberately the opposite: retain Apple's class driver and consume its Core Audio device, if one becomes usable.
https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations

Apple documents aggregate devices as combining existing real devices/taps; that is not itself a substitute for a missing hardware device or missing stream formats:
https://developer.apple.com/documentation/coreaudio
https://developer.apple.com/library/archive/documentation/MusicAudio/Conceptual/CoreAudioOverview/ARoadmaptoCommonTasks/ARoadmaptoCommonTasks.html

## Candidate architecture B: narrow device-level control, Apple retains interfaces

This is the more direct research question. The device-level control path might permit a limited vendor-specific initialisation operation while Apple continues to own interfaces 2/4/5. However:

- the exact original startup path includes SetConfiguration and interface rematching; those are not safe to reproduce while Apple's audio service owns the interfaces;
- the historical C0/85 polling attempt on modern macOS ended with `kIOReturnNoDevice` and a changed session identity; do not repeat it;
- a request that changes firmware/device state could invalidate Apple's cached descriptors or disturb the active class driver;
- a successful endpoint-zero transfer would not establish that Apple re-parses the interfaces or exposes working audio.

Therefore no vendor request, SetConfiguration, reset, re-enumeration, alternate-setting change, interface open, or stream operation is authorised by this research note.

## Evidence-gated next steps

1. On the M1 Pro, collect a fresh read-only snapshot of `UsbExclusiveOwner` for the device and interfaces 2, 4 and 5, plus the existing Core Audio inventory. Do not infer current ownership from the old PID.
2. Record whether ordinary device-level `USBDeviceOpen()` succeeds and close it immediately. The existing hardware-readiness candidate does this without issuing a request.
3. If the device-level open fails, stop the device-control branch. No seize or service eviction.
4. If it succeeds, do not immediately send a request. First map the original device-level request's side effects and determine whether any harmless read-only request is documented. The old C0/85 poll is not to be repeated.
5. Independently inspect whether Core Audio publishes any Mbox input/output streams, channel counts, and formats. If it does, prototype the Apple-driver-as-backend bridge without opening USB interfaces.
6. If Apple publishes no usable streams after any separately approved safe initialisation, this bridge is not viable; do not claim that a virtual HAL plug-in can conjure the missing physical audio transport.

## Current decision

- Direct user-space ownership of interfaces 2/4/5 while `usbaudiod` holds them: **blocked**.
- Seize, stopping `usbaudiod`, dext/DriverKit, or security-policy changes: **excluded**.
- Device-level control while Apple owns child interfaces: **unresolved, worth investigating separately, not yet approved for live requests**.
- Apple class driver as the PCM backend: **conditional possibility; depends on usable Core Audio streams appearing**.
- No hardware operations were performed for this note.
