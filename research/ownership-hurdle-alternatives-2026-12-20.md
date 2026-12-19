# Ownership hurdle: new macOS control points and an external bridge fallback

Date: 2026-12-20

## Executive finding

The ownership hurdle has two materially different possible solutions that were not previously separated clearly:

1. **Prevent Apple's USB audio class driver from attaching to this device** using Apple's documented `InhibitAudioClassDriver` property. Apple documents this for a codeless driver extension (dext), including the case where the eventual audio implementation is an AudioServerPlugIn. This is the cleanest direct way to avoid a race for interfaces, but it conflicts with the project's current no-dext constraint and has a signing/activation gate.
2. **Mediate the interface user-client open** using Endpoint Security's `ES_EVENT_TYPE_AUTH_IOKIT_OPEN`. Apple Developer Technical Support says this can block IOKit user-client opens, and specifically distinguishes the device-level user client from the interface-level user client. This is a potentially narrower route to stop `usbaudiod` acquiring interfaces 2/4/5 before our process opens them. It is not a way to inspect or interrupt an already-open USB session, and it requires Apple's restricted Endpoint Security entitlement plus user approval.

A third, hardware-level fallback is a USB host-to-gadget bridge: a separate Linux board owns the Mbox and presents a new standards-compliant USB Audio device to the Mac. This avoids macOS competing for the Mbox interfaces altogether, at the cost of extra hardware, latency and a Linux implementation of the still-unmapped second capture path.

## 1. Apple-supported class-driver inhibition

Apple TN3190, section **Extending the Apple USB Audio class driver**, documents a codeless dext using `com.apple.driver.AppleUSBMergeNub` to merge properties onto an `IOUSBHostDevice`. It specifically documents:

- `InhibitAudioClassDriver = true`
- the property is attached to the `IOUSBHostDevice` service;
- Apple USB Audio will not load or provide audio services for that device when the property is true;
- an AudioServerPlugin without a dext must still provide and install a codeless dext to inhibit the Apple class driver.

Apple also says it recommends the built-in class driver where possible. Source: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations (section “InhibitAudioClassDriver”).

### Why it matters here

If Apple class-driver attachment is what causes `usbaudiod` to hold interfaces 2/4/5, a matching codeless dext could stop that attachment before the ownership contest begins. The existing AudioServerPlugIn could then own the audio interfaces through ordinary user-space USB APIs, without killing `usbaudiod` or using seize.

This is different from writing a full DriverKit USB/audio driver. Apple's documentation describes a codeless dext as a minimal extension with an empty subclass, but it is still a system extension/deployment artifact. It must not be described as “no driver extension” or assumed to avoid signing, entitlement, activation or user-consent requirements.

### Constraint status

- Technically documented by Apple.
- Violates the current no-dext rule.
- Does not solve the four-input transport by itself; we would still need interface 5 / endpoint 0x86.
- Does not justify changing the project direction without explicit user approval.

This should remain the leading *direct-device* fallback if the no-dext constraint is ever relaxed.

## 2. Endpoint Security: block the interface open, not the USB device open

A June 2025 Apple DTS response initially recommends blocking the user-client open rather than racing to open the interface. A September 2025 DTS response on USB device blocking is more specific:

- Apple says `ES_EVENT_TYPE_AUTH_IOKIT_OPEN` can block IOKit user-client opens on macOS 26 and later.
- The event represents a call to `IOServiceOpen()`.
- The USB device-level client (for example, `AppleUSBHostDeviceUserClient`) is distinct from the interface-level client. Blocking the device-level open alone may not prevent the actual interface operation.
- The DTS engineer says the interface open should produce its own authorization request, which is the level relevant to blocking the audio interface.
- The Endpoint Security IOKit-open event does not expose or control the USB data transfers after a user-client connection is established.

Sources:
- https://developer.apple.com/forums/thread/800824
- https://developer.apple.com/forums/thread/787193
- https://developer.apple.com/documentation/endpointsecurity/es_event_type_auth_iokit_open
- https://developer.apple.com/documentation/endpointsecurity/es_event_iokit_open_t

### A narrowly scoped Mbox experiment, if entitlement is available

A purpose-built authorization policy could be designed to:

1. Match the Mbox by its IOKit registry path / parent registry ID and interface service, not merely by process name or VID/PID text.
2. Identify the actual interface-level user-client class and interface number.
3. Deny only the `usbaudiod` attempt to open interfaces 2, 4 and 5.
4. Allow the Mbox control interface and all unrelated devices/processes.
5. Allow the project's own USB process to open the interfaces normally.
6. Record authorization decisions and the subsequent IORegistry/AudioObject lifecycle so we can tell whether Apple stops publishing the empty device or whether another layer is responsible.

This is a proposed experiment, not a claim that the current project can already do it. It must first identify the exact interface-level class and event metadata on the target macOS build. It must never blanket-block USB or broadly deny Apple system processes.

### Hard gate

Apple documents `com.apple.developer.endpoint-security.client` as a restricted entitlement that must be requested from Apple; without it, `es_new_client()` fails with `ES_NEW_CLIENT_RESULT_ERR_NOT_ENTITLED`. The user must also approve the client through the system privacy controls. This is a substantial distribution/development gate and may be incompatible with the no-paid-membership/no-privileged-system-extension preference.

Sources:
- https://developer.apple.com/documentation/BundleResources/Entitlements/com.apple.developer.endpoint-security.client
- https://developer.apple.com/documentation/endpointsecurity/es_new_client

### Critical limitation

Endpoint Security can prevent a new IOKit user-client connection. It cannot take over an already-open interface, inspect audio packets, or revoke a live isochronous stream. It would need to be installed and active before the relevant `usbaudiod` interface opens. This is a gate-before-ownership strategy, not a post-ownership escape hatch.

## 3. A physical USB host-to-gadget bridge

If macOS will not permit a supported direct-device ownership path, a separate bridge can move the ownership conflict off the Mac:

- The Mbox plugs into a small Linux host. Linux owns its USB interfaces and runs the Mbox protocol.
- The bridge presents itself to the Mac as a separate USB Audio Class device (ideally UAC2).
- The Mac sees a standards-compliant 4-input / 2-output device, rather than the Digidesign Mbox USB identity.
- Linux USB gadget `f_uac2` supports configurable capture/playback channels, sample rates and sample sizes; current kernel documentation describes its ConfigFS controls.

Sources:
- https://docs.kernel.org/next/usb/gadget-testing.html
- https://github.com/torvalds/linux/blob/master/Documentation/ABI/testing/configfs-usb-gadget-uac2

### Important limitations

- The Linux Mbox 2 quirk currently uses interface 4 only for capture; interface 5 is ignored. The bridge still needs the original driver's interface 4/5 mapping and timing to deliver all four input channels.
- The board must have independent USB host and USB device controllers (or a separate host controller added over PCIe). A single USB OTG controller cannot be host and gadget simultaneously. Raspberry Pi CM4 community documentation confirms this limitation for its shared OTG controller: https://forums.raspberrypi.com/viewtopic.php?t=312809
- This introduces a second USB hop, additional buffering and latency. It is a fallback architecture, not the preferred direct Mac solution.

## 4. A separate Apple class-driver investigation: UAC1 clock inference

Apple TN3190 notes that UAC1 does not robustly describe which streams share a clock. Apple's USB audio driver attempts to infer the clocking model from supported sample rates and endpoint synchronization types, but Apple says this is not always possible.

The Mbox 2 is a UAC1 device with three relevant streaming interfaces in the original topology (playback 2, capture 4, capture 5). The two capture interfaces use synchronous endpoints, while playback has its own asynchronous/feedback arrangement. This does not prove a clock-inference failure, but it is a credible candidate for why Apple's generic class driver might fail to construct valid engines even though the descriptors enumerate.

Source: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations (ADC1 limitations and endpoint synchronization sections).

Next static-analysis step: trace the AudioControl Terminal Link graph for interfaces 2/4/5, compare each stream's Type I format/rate descriptors and synchronization attributes, and reconstruct the clock relationship expected by the original Digidesign engine. Keep this separate from the ownership question: a driver can own an interface and still fail to create a valid stream.

## 5. Recommended investigation order

1. Continue with the no-hardware, read-only lifecycle observer to establish which services and user-client classes appear for interfaces 2/4/5 and the timing of `usbaudiod` attachment.
2. Research whether the required Endpoint Security entitlement is realistically obtainable for this individual project. Do not implement an ES extension or attempt to block Apple processes without explicit approval.
3. In parallel, map the original UAC1 Terminal Link / clock graph and the two capture engines from the Mavericks binary.
4. Keep the codeless `InhibitAudioClassDriver` route documented as the cleanest direct-device escape hatch if the no-dext rule changes.
5. Keep the Linux host-to-gadget bridge as an architectural fallback if macOS direct ownership proves impossible under the chosen security constraints.

## Decision summary

The ownership hurdle is no longer just “how can our app open an interface that `usbaudiod` already owns?” There are two better-framed possibilities: prevent the class driver from attaching (Apple's documented dext mechanism), or selectively prevent its interface-level user-client open before it owns the interface (Endpoint Security, subject to entitlement and exact event verification). If both are excluded, a separate USB bridge can isolate the Mbox from macOS ownership entirely.
