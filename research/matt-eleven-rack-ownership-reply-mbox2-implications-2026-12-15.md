# Matt Eleven Rack ownership reply — implications for Mbox 2 — 15 December 2026

## Matt's direct answer

Matt Housley replied on 14 December 2026 to the project's question about ordinary USB opens, seize, SIP and signing:
https://github.com/Matt-Housley/eleven-rack-driver/issues/2#issuecomment-7697458821

The important points are:

- `USBDeviceOpen()` opens the USB device, not an individual interface. An interface-level driver does not automatically prevent a device-level open.
- The Eleven Rack's audio-streaming interfaces are vendor-specific, so Apple's class audio driver does not match them. Matt opens those audio interfaces with ordinary `USBInterfaceOpen()`, without seize.
- The Eleven Rack's `USBDeviceOpenSeize()` fallback is not part of normal audio operation. Matt believes it mainly handles stale device-level owners such as an orphaned copy of `erengine`; he says the historical reason for adding it is not recorded, and he has no usage data showing how often it fires.
- Matt confirms his intended development configuration keeps SIP fully enabled and Startup Security at Full Security. Ad-hoc signing is sufficient for development; a paid Developer ID is for frictionless public distribution/notarisation.

## Why this does not establish Mbox 2 audio-interface availability

The Mbox 2 is materially different from the Eleven Rack at the USB interface-ownership boundary.

The user's Mbox 2 IORegistry capture from 19 November 2026 showed:
- `UsbExclusiveOwner = "pid 84971, usbaudiod"` on interfaces 1–5;
- no `UsbExclusiveOwner` property on interface 6;
- interface 6 is vendor-specific and ordinary access to it succeeded, after which the interface object was immediately released.

The standard Mbox 2 default audio engine requires interfaces 2 (playback), 4 (capture) and 5 (capture). These are among the interfaces that the historical capture explicitly identified as exclusively owned by Apple's `usbaudiod`.

This distinction matters:

- A successful **device-level** `USBDeviceOpen()` or device-level control request does not grant ownership of interfaces 2, 4 or 5.
- A successful ordinary open of **interface 6** does not demonstrate that the audio interfaces are available; interface 6 is a separate, vendor-specific, unowned interface.
- Matt's Eleven Rack experience is not evidence that Mbox 2's audio interfaces can be opened while `usbaudiod` owns them. His reason ordinary audio works is specifically that Apple does not match the Eleven Rack's vendor-specific audio interfaces.

## Consequence under the Mbox 2 project rules

The existing Mbox diagnostic bridge uses ordinary `USBInterfaceOpen()`. The IOUSBFamily user-client source shows ordinary `open(false)` still requests an exclusive provider open; it merely omits `kIOServiceSeize`:
https://github.com/opensource-apple/IOUSBFamily/blob/master/IOUSBUserClient/Classes/IOUSBInterfaceUserClient.cpp

Therefore, if a fresh `UsbExclusiveOwner` read still names `usbaudiod` on Mbox 2 interfaces 2, 4 or 5, the existing user-space IOUSBLib path cannot claim those interfaces through ordinary open. The project must stop at that ownership boundary. It must not:
- use `USBInterfaceOpenSeize` or `USBDeviceOpenSeize`;
- terminate or kill `usbaudiod`;
- reset/re-enumerate the Mbox 2 to dislodge the owner;
- alter SIP, Startup Security or system security settings.

A device-level open may still be useful for bounded device-level diagnostics, but it is not a substitute for access to the three audio-streaming interfaces. No further device-level USB requests are proposed here; the previous firmware-polling session ended with a `kIOReturnNoDevice` result and changed USB session identity, and no additional live requests are authorised.

## Next research boundary

When the Mac is available, first perform a read-only refresh of `UsbExclusiveOwner` for interfaces 2, 4 and 5. If `usbaudiod` remains the owner, do not run an interface-open test. Further work should be limited to researching a documented, cooperative way for the system audio service to relinquish the interfaces without force, or determining whether the no-seize user-space architecture is blocked on this macOS/device combination. Do not assume such a cooperative release mechanism exists.

## Evidence boundary

This note combines Matt's direct project reply, the user's historical IORegistry evidence, and static IOUSBFamily source. The historical owner capture does not prove the owner remains the same today. No USB request, interface open, reset, or system-driver change was performed for this note.
