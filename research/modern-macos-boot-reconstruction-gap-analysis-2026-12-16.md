# Modern macOS Mbox 2 boot reconstruction — evidence gaps and next proof steps

**Date:** 16 December 2026  
**Target:** Standard Digidesign Mbox 2, VID `0x0dba`, PID `0x3000`, revision `0x0138`  
**Modern host:** MacBookPro18,3, Apple M1 Pro, arm64, macOS 27.0.1 build 26A434  
**Legacy reference:** Mavericks 10.9.5 build 13F1911, x86_64, original driver 10.3.9f4 / 10.3.9.12  
**Method:** Evidence reconciliation and read-only/static planning. No USB request, interface open, configuration change, reset, stream start, service manipulation, or hardware test was performed.

## Executive result

The original Mavericks boot sequence is sufficiently reconstructed to serve as a reference model. The unresolved task is to establish which phases have already happened, which phases modern macOS performs differently, and where the legacy path is blocked by Apple's current USB-audio ownership model.

The modern M1 Pro evidence currently proves:

- macOS enumerates the correct Mbox 2 at full speed (12 Mb/s), with configuration 1 active.
- The complete 646-byte configuration descriptor and all seven interfaces were captured previously.
- The vendor-specific interface 6 was matched, its descriptors queried, and ordinary access was previously opened successfully for a bounded read-only descriptor operation.
- Interfaces 1–5 were associated with `usbaudiod` in the saved IORegistry/log evidence.
- The one-byte legacy handshake request previously completed successfully at least twice with response `0x01`; a later bounded poll ended with `kIOReturnNoDevice`, zero transferred bytes, and a changed USB service/session identity.
- Audio MIDI Setup can list the device, but the saved modern audio inventory reported no valid formats / no usable input or output channels.

This does **not** prove that the legacy firmware handshake completed, that the device-specific audio engine was created, or that the Mbox is ready for streaming. The legacy handshake returns void; response `0x01` means retry, not ready.

## 1. Legacy-to-modern phase map

| Legacy Mavericks phase | Original-driver evidence | Modern macOS evidence | Current conclusion |
|---|---|---|---|
| Device discovery / revision | VID/PID and AudioControl descriptor lookup | Correct identity and revision observed; descriptors captured | Complete; do not repeat |
| Set configuration 1 | `UsbSetConfiguration(1,false)` opens provider, calls SetConfiguration, conditionally closes | Configuration 1 already active in saved modern snapshots | Already satisfied; do not resend |
| Find AudioControl / read revision | Finds class 1/subclass 1/protocol 0 and reads `bcdDevice` | AudioControl interface and revision visible in descriptors/registry | Complete at discovery level |
| Rematch interface 0 | Synchronous IOService matching/registration; failure prevents engine creation, but handshake still runs | Interface 0 is present in the seven-interface configuration; its ownership/modern matching role is not yet proven | Needs read-only service-tree correlation; do not rematch |
| Rematch interface 6 | Synchronous IOService matching/registration; failure prevents engine creation | Interface 6 is vendor-specific, matched, and previously opened ordinarily for descriptor access | Modern discovery/access analogue established; not proof of legacy rematch semantics |
| Firmware poll | `C0/85`, value 1, index 1, length 1; response 1 retries after 300 ms, up to 30 retries; void return | Previous bounded poll: successful one-byte response 1, then `kIOReturnNoDevice`; service/session identity changed | Incomplete and unresolved; no further requests authorised |
| Create audio engines | Runs only after both interface rematch gates; engine-creation IOReturn is final initHardware gate | No evidence that a replacement engine was created; Apple class driver has no valid formats | Not reached / blocked in current design |
| Create services for interfaces 2–5 | Four service objects are constructed | Interfaces 1–5 associated with `usbaudiod`; ordinary opens on 2/4/5 previously returned exclusive access | Ownership conflict is evidenced; no seize or eviction |
| Configure stream alternates and rates | Alt 0 on 2–5; alt 3 on 2/4/5; SET_CUR 48 kHz to 0x03, 0x85, 0x86 | No alternate-setting or sample-rate changes were attempted in the modern session | Not reached; do not attempt while ownership unresolved |
| Register engine | After configuration and controls | No custom HAL engine or usable Apple stream inventory established | Not reached |
| Start isochronous I/O | Separate later Core Audio start; asynchronous isochronous frame lists | No Mbox isochronous audio I/O implemented or tested | Not reached |

## 2. Critical distinction: legacy rematching is not a modern USB operation to replay

The Mavericks driver is a kernel extension. Its `UsbRematchInterface(n)` helper finds an interface and calls synchronous `IOService::registerService(2)`. It is not a USB SET_INTERFACE request and is not the same thing as opening an interface in a user process.

On the modern host, the relevant interface services are already created by the USB host stack. Interface 6 was already matched, and configuration 1 was already active. Replaying the old SetConfiguration or rematch sequence would be both semantically different and potentially disruptive to the Apple audio interfaces. The modern implementation should discover existing services and establish their current state read-only; it should not imitate legacy kernel service-registration calls.

The modern IOUSBHost framework documents interface sessions as exclusive: only one service at a time may open a given interface session. This is consistent with the observed exclusive-access failures on interfaces 2/4/5. It does not create a supported user-space method for evicting `usbaudiod`, and the project will not use seize, force-open, process termination, or service manipulation as a workaround.

## 3. Architecture gate that must be stated plainly

Apple's TN3190 says that an AudioServerPlugIn without a DriverKit extension must provide and install a codeless dext to set `InhibitAudioClassDriver`; otherwise the built-in USB Audio class driver remains eligible to attach. The project has explicitly ruled out the dext/DriverKit route.

That creates a real unresolved platform constraint for the proposed combination of a custom AudioServerPlugIn and direct ownership of Mbox audio interfaces. We must not describe the AudioServerPlugIn route as ready or assume it can take over interfaces 2/4/5 while `usbaudiod` owns them.

This is an architecture feasibility gate, not a reason to reverse the user's security/DriverKit decision. The remaining no-dext options must be evaluated against actual macOS APIs and observed device state:

1. Determine whether Apple's existing class-driver path can expose usable streams for this device (current saved inventory says no valid formats).
2. Determine whether a custom user-space USB process can safely use only an interface not owned by `usbaudiod` for device-specific control, without interfering with the class driver. Interface 6 is the only previously demonstrated ordinary-open path; its protocol purpose remains unproven.
3. If neither route provides a supported path to initialise the device and expose audio, report the blocker clearly rather than inventing an ownership workaround.

## 4. The modern `kIOReturnNoDevice` event: what is known and what is not

Known observations:

- A one-byte request returned successfully with response `0x01`; the legacy driver would wait 300 ms and retry.
- A later attempt in the bounded poll returned `kIOReturnNoDevice` with zero bytes.
- After the error, macOS still showed the Mbox, but its IORegistry service ID and USB session ID differed from the pre-poll snapshot.
- The test did not issue ResetDevice, ReEnumerateDevice, SetConfiguration, alternate-setting changes, seize, or stop `usbaudiod`.

Not established:

- Whether the USB host stack terminated/recreated the device service independently.
- Whether the IOUSBLib device/interface object became stale after an external service transition.
- Whether a power-management transition, port/hub event, timeout, or host-controller event preceded the failure.
- Whether the device itself reset or disconnected electrically.
- Whether the original Mavericks routine would have seen the same event.

The next evidence must be read-only: correlate the exact historical test time with unified USB/usbaudiod/kernel logs and compare before/after registry snapshots. Do not repeat the request to try to reproduce it.

## 5. Remaining original-driver evidence required

The private static collection packet already targets the lifecycle methods and engine/service functions. The next collection from the original Mavericks binary should prioritise:

1. Full bodies and callers for `performPowerStateChange` and `performStop` (addresses `0x505c` and `0x506e`). Establish whether suspend/stop tears down interface sessions, changes alternates, or invokes any reset wrapper.
2. The exact interface-record and alternate-setting table bytes, with every field traced to its consumer.
3. The complete `CreateAudioInterfaceServices` and `ReacquireInterfaces` call graph, including the exact interfaces acquired, acquisition order, and failure unwind.
4. The actual transfer implementations for the default profile: playback interface 2 / endpoint 0x03, capture interfaces 4/5 / endpoints 0x85/0x86, feedback endpoint 0x83, and their async frame-list geometry.
5. Any external or property-triggered path that can invoke `DigiHandshake::Do()`; keep it separate from normal boot unless a caller proves otherwise.

The raw disassembly remains private. Only reviewed interpretations and small non-proprietary evidence tables should be committed.

## 6. Modern-host evidence required next (read-only)

When the Mac is available, collect the following without opening or changing USB interfaces:

- A timestamped `system_profiler SPUSBDataType` snapshot and IORegistry tree for the Mbox device and all seven child interface services.
- For each interface 0–6: service ID, location ID, interface number/class/subclass/protocol, current alternate setting, matched driver/client association, and any termination/creation timestamps available from logs.
- Read-only Core Audio inventory: device UID, transport, input/output stream objects, channel counts, nominal/available rates, physical/virtual formats, active state, and hog PID. The existing `tools/mbox2-coreaudio-readonly-inventory.cpp` is designed for this; it has not yet been built/run on the Mac.
- A narrow unified-log export around the already-recorded `kIOReturnNoDevice` test time, filtering USB host, IOUSB, AppleUSBAudio, and `usbaudiod` messages. Do not broaden into unrelated personal/system logs.
- A fresh read-only inventory of whether interface 6 is still ordinarily accessible, but do not open it as part of this collection unless separately authorised.

These observations distinguish host enumeration, interface matching, Core Audio publication, and physical-device state without sending a USB request or changing ownership.

## 7. Explicit stop conditions

The implementation must stop and report status on any of the following:

- `kIOReturnExclusiveAccess` on an audio interface;
- `kIOReturnNoDevice` or service/session identity change;
- unexpected transfer length or response;
- interface/endpoint descriptor mismatch;
- any need to seize, evict, kill `usbaudiod`, inhibit the Apple driver via a dext, reduce SIP/security, or reset/re-enumerate the device.

No automatic retry may cross one of these boundaries. Any future hardware-changing test requires a separately described plan and explicit user approval.

## 8. Current priority order

1. **Close the static lifecycle gap**: recover full `performPowerStateChange` and `performStop` bodies, then finish the service-reacquisition and transfer call graph.
2. **Explain the existing modern disconnect event** using read-only logs and service snapshots; do not reproduce it.
3. **Prove the modern ownership/audio-publication boundary** with read-only IORegistry and Core Audio inventories.
4. Only after those findings, write a modern boot state machine that models the actual host path and explicit blocked/failed states. Do not encode guessed USB requests or imply that the legacy boot sequence can simply be replayed on modern macOS.

## Sources

- Apple TN3190, USB audio device design considerations: https://developer.apple.com/documentation/technotes/tn3190-usb-audio-device-design-considerations
- Apple IOUSBHostInterface session/open documentation: https://developer.apple.com/documentation/usbdriverkit/iousbhostinterface/open
- Apple IOUSBHost framework overview: https://developer.apple.com/documentation/iousbhost/
- Project evidence: `research/reconstructed-standard-mbox2-boot-sequence-2026-12-15.md`; `research/usb-configuration-wrapper-and-init-hardware-gates-2026-12-16.md`; `research/milestone-1-usb-startup-2026-12-07.md`; `research/modern-macos-interface-6-endpoint-discovery-2026-11-19.md`; `research/apple-silicon.md`; `research/mbox2-current-source-engine-readiness-audit-2026-12-15.md`.

No proprietary binary or raw disassembly is included in this public note.


## Linux's standard Mbox 2 boot and 24-bit USB path — 2026-12-16

Current upstream Linux source provides an independent, device-specific implementation reference for VID:PID 0x0dba:0x3000:

- The Linux quirk defines interface 2 / alternate 2 / endpoint 0x03 as stereo S24_3BE playback at 48 kHz.
- It defines interface 4 / alternate 2 / endpoint 0x85 as stereo S24_3BE capture at 48 kHz.
- It ignores interface 5 and treats interface 6 as MIDI.
- Its boot path checks for a 646-byte pre-boot configuration descriptor, polls a vendor request until BOOT_READY, refreshes the device descriptor, resets configuration, then sends 48 kHz class sample-rate requests for endpoint indices 0x85, 0x86 and 0x03.

This provides a strong independent cross-check for 24-bit stereo USB streaming and useful boot-lifecycle clues. It does not prove that the Linux path exposes four simultaneous capture channels; the device-specific quirk describes one stereo capture stream and ignores interface 5.

Do not execute or port the Linux boot sequence as-is: it performs a configuration reset and control writes, and its boot request tuple (bmRequestType 0x85 / bRequest 0xc0 / 18-byte response) differs from the separately reverse-engineered one-byte firmware handshake (bmRequestType 0xc0 / bRequest 0x85). Reconcile those stages from original-driver call flow before implementation.

Full analysis: [Linux standard Mbox 2 24-bit USB evidence](https://github.com/Jezzagitnz/mbox2-resurrection/blob/research/firmware-class-compliant-parallel/research/standard-mbox2-tusb3200c-firmware-feasibility-2026-12-16.md).


## 9. 16 December correction: Linux and Mac boot polls share the same request pair

A parameter-order audit of Linux's `snd_usb_ctl_msg()` call exposed an error in the earlier comparison. The Linux helper arguments are ordered as **request, requesttype, value, index, data, size**. Therefore the Mbox call:

```c
snd_usb_ctl_msg(dev, usb_rcvctrlpipe(dev, 0),
                0x85, 0xc0, 0x0001, 0x0000,
                &bootresponse, 0x0012);
```

means:

- `bmRequestType = 0xC0` (vendor, device-recipient, IN)
- `bRequest = 0x85`
- `wValue = 0x0001`
- `wIndex = 0x0000`
- `wLength = 18`

This is the **same bmRequestType/bRequest pair** as the separately reconstructed original Mac driver's one-byte `C0/85` handshake. It is not a request with bmRequestType 0x85 and bRequest 0xc0, as the earlier draft stated.

The parameter tuples are still materially different:

| Field | Original Mac handshake | Linux boot poll |
|---|---:|---:|
| bmRequestType | 0xC0 | 0xC0 |
| bRequest | 0x85 | 0x85 |
| wValue | bool + 1 (1 or 2) | 0x0001 |
| wIndex | 0x0001 | 0x0000 |
| wLength | 1 | 18 |
| Observed response interpretation | byte 0x01 causes retry | first byte 0x02 means BOOT_READY; 0x01 means BOOT_LOADING |

The common request pair strongly suggests related device-specific boot/status functionality, but the different index and transfer length mean we must **not** assume the transactions are interchangeable. The next static task is to recover the original driver's caller context and determine what index 0 versus index 1 selects, and whether the Mac's one-byte handshake is a separate post-boot stage.

This correction is based on static source reading only. No USB request, retry, configuration reset, alternate-setting change or other hardware operation was performed. The previously recorded bounded runtime poll remains a stop condition; do not repeat it based on this finding alone.

Source: Linux `snd_usb_mbox2_boot_quirk()` in https://github.com/torvalds/linux/blob/master/sound/usb/quirks.c and rendered argument labels at https://codebrowser.dev/linux/linux/sound/usb/quirks.c.html (lines 910 onward).
