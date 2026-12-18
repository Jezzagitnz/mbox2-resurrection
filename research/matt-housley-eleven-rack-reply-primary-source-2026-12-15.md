# Primary-source reference: Matt Housley's Mbox 2 / Eleven Rack reply

**Author:** Matt Housley  
**Repository:** [Matt-Housley/eleven-rack-driver](https://github.com/Matt-Housley/eleven-rack-driver)  
**Discussion:** Issue #2  
**Direct permalink to Matt's reply:** https://github.com/Matt-Housley/eleven-rack-driver/issues/2#issuecomment-7697458821  
**Reply ID:** 7697458821  
**Date:** 14 December 2026 (as shown in the project discussion)

> “The seize is a fallback, not part of how normal audio works”

The permalink above is the authoritative, complete response. This repository intentionally links to Matt's original comment rather than reproducing the full third-party response; the concise technical summary below records the points relevant to this project.

## Summary of Matt's answers

### USB ownership and seize
- `USBDeviceOpen()` opens the device itself, not its interfaces. A class driver owning an interface does not automatically prevent a device-level open.
- Eleven Rack audio-streaming interfaces 3 (OUT) and 4 (IN) are vendor-specific, so Apple's class audio driver does not claim them. Matt's engine opens them with ordinary `USBInterfaceOpen()`.
- The `USBDeviceOpenSeize()` fallback is intended for a stale device-level owner, most likely an orphaned instance of Matt's own engine. It is not part of normal audio startup and is not used to take audio interfaces away from Apple's audio driver.
- Matt recommends checking `UsbExclusiveOwner` on each `IOUSBHostInterface` before attempting interface access. The property identifies the current open owner.
- Matt's reply specifically cautions that if Apple's audio driver has claimed the Mbox 2 audio-streaming interfaces, seizing is not the solution.

### Security and signing
- Matt's design target is SIP enabled and Startup Security at Full Security.
- The architecture uses a Core Audio HAL plug-in, an ordinary user-space IOUSBLib process, and POSIX shared memory.
- For development, ad-hoc signing is sufficient; a paid Apple Developer Program membership is not required. A Developer ID and notarisation are distribution conveniences.

### Audio architecture lessons
- IOUSBLib's plug-in interfaces are deprecated but remain Matt's user-space path for isochronous USB on Apple Silicon.
- The difficult engineering problem was clock synchronisation across Core Audio, USB isochronous transfers and the shared ring buffer—not SIP or kernel extensions.
- Matt recommends keeping the HAL real-time IO path free of blocking calls and logging.

## Mbox 2-specific interpretation

The Eleven Rack's success with ordinary interface opens does not prove the Mbox 2 can do the same. Matt's explanation is that the Eleven Rack's vendor-specific audio interfaces are not claimed by Apple's class audio driver.

Our historical Mbox 2 IORegistry capture from 19 November 2026 recorded `UsbExclusiveOwner = "pid 84971, usbaudiod"` on interfaces 1–5, including the Mbox 2 standard-default audio interfaces 2, 4 and 5. Interface 6 had no owner property in that capture. This is why the Mbox 2 ownership problem remains a separate blocker.

Under this project's explicit constraints:
- ordinary, non-seizing access only;
- no `USBInterfaceOpenSeize()` or `USBDeviceOpenSeize()`;
- do not kill or detach `usbaudiod`;
- no SIP or Startup Security weakening;
- no reset or re-enumeration as an ownership workaround.

When the Mac is next available, refresh `UsbExclusiveOwner` read-only before any further interface operation. If it still names `usbaudiod` on interfaces 2, 4 or 5, stop and research a documented cooperative release mechanism rather than attempting to seize.

## Source integrity

This file is a research index and technical summary, not a transcript. Matt's complete original response remains at the direct GitHub permalink above, preserving its full wording and context.
