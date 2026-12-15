# Boot call graph and engine-readiness audit — 15 December 2026

## Purpose

Consolidate the already-resolved Mavericks interface-rematching work and move the boot investigation forward into the first concrete engine initialisation stage. This note corrects the 15 December investigation plan: `UsbRematchInterface()` is not an unresolved provider-method problem. Its relevant vtable targets were resolved against the Mavericks 10.9.5 IOUSBFamily build in the 7 December analysis.

The immediate remaining question is what `RayEngine::initHardware()` does at its virtual call through slot `+0xcf0`, and whether that call is the entry to `CreateAudioInterfaceServices()` at `0x7b08`.

## 1. Confirmed startup call graph

The existing static analysis records this original-driver path:

1. `MaudioShDrRayUsbDevice::start` (`0x4d18`) stores the USB device/provider object at `this + 0xe0`.
2. `initHardware()` (`0x4da4`) identifies the device variant and obtains the provider.
3. It calls `UsbSetConfiguration(1, false)` (`0x5118`).
4. It finds the AudioControl interface (class 1, subclass 1, protocol 0, wildcard alternate setting) and reads `bcdDevice`.
5. It calls `UsbRematchInterface(0)` (`0x51b2`) and, on the relevant branch, `UsbRematchInterface(6)`.
6. It calls `FirmwareHandshake(false)` (`0x4fc6`).
7. On the permitted path it calls the concrete `RayDevice::CreateAudioEngines()` override (`0xc9ca`).

The one-byte handshake is a synchronous control read (`0xc0/0x85`, value 1, index 1, length 1). A successful response byte `0x01` causes a 300 ms retry; an error or any other byte exits the loop. The routine returns `void`, so its return does not prove firmware acceptance and is not itself the Boolean success result of `initHardware()`.

## 2. UsbRematchInterface is already resolved

The version-matched Mavericks vtable/relocation analysis recorded in `research/milestone-1-usb-startup-2026-12-07.md` and `research/usb-interface-lifecycle.md` resolves the rematcher's important calls:

| Operation in `UsbRematchInterface` | Resolved target | Meaning |
|---|---|---|
| Provider slot `+0x898` | `IOUSBDevice::FindNextInterface` | Enumerate matching interface objects |
| Candidate slot `+0x8b0` | `IOUSBInterface::GetInterfaceNumber` | Read interface number |
| Candidate slot `+0x5b0`, argument 2 | `IOService::registerService(2)` | Synchronous service registration/matching |

The candidate object is retained/released through inherited `OSObject` slots `+0x20`/`+0x28`. The call with option 2 is `kIOServiceSynchronous`. It is not `SetAlternateInterface(2)`, a USB control request, or a reset.

This resolution is already version-matched to the Mavericks reference. Do not repeat it as an open task. Also do not attempt to reproduce kernel `IOService::registerService` from the modern user-space process; the user-space implementation must use the supported IOUSBLib interface enumeration/open route and normal ownership rules.

## 3. What happens after CreateAudioEngines

The derived `RayDevice::CreateAudioEngines()` at `0xc9ca` allocates a `RayEngine`, initialises it using stored device state/dictionary, and registers it if initialisation succeeds. It is not the base-class stub at `0x547a` (which returns `0xe00002bc`).

The subsequent `RayEngine::initHardware()` at `0xb64c` is recorded as:

1. Call superclass engine initialisation through vtable slot `+0x9f0`.
2. Determine the Mbox model using product ID/device type.
3. Set audio sample format byte order to little-endian.
4. Call a virtual method through slot `+0xcf0`.
5. If that call succeeds, call `CreateStreams()` at `0xb86a`.
6. Configure and obtain stream objects held at `this + 0xe0` and `this + 0xd0`.
7. Call `CreateControls()` at `0xba68`.
8. Perform final engine configuration calls.

The `+0xcf0` target is still unresolved in the published notes. It is the most important next call to identify because it occurs before stream creation and gates the subsequent path.

## 4. Strong candidate for the +0xcf0 target: CreateAudioInterfaceServices

The routine `CreateAudioInterfaceServices()` at `0x7b08` (end `0x7c49`) is already partially reconstructed. It:

- obtains an interface provider from engine state at `this + 0x118`;
- enumerates USB interface objects;
- compares each interface number against the four records in `kStreamInterfaceE` (interfaces 2, 3, 4 and 5);
- wraps each matching interface in a `MaudioShDrRayUsbInterfaceService`;
- registers each new service with an engine-owned manager/collection at `this + 0x120`;
- returns `0xe00002bc` if an interface or service cannot be obtained.

This is a plausible candidate for the `+0xcf0` call in `RayEngine::initHardware()`, because the call precedes `CreateStreams()` and the service factory prepares the four interface services that streams subsequently use. **It is not yet proven to be the target.** Confirmation requires the `RayEngine` vtable relocation entry at the correct Itanium ABI address point, or a direct caller reference from the disassembly of `0xb64c`.

If confirmed, the engine-level startup sequence would be: initialise base engine → prepare/register the four USB streaming-interface services → construct streams → create controls → final engine configuration. This would be a substantial clarification of the old driver's internal startup sequence, but it would still not prove that the modern user-space process can access interfaces 2–5 while `usbaudiod` owns them.

## 5. LED/readiness status

No current static note establishes a specific LED-control request, LED register, or LED state transition in the startup path. In particular:

- USB enumeration and descriptor reads are not firmware initialisation.
- Interface 0/6 service matching is not a firmware command.
- The Mavericks one-byte handshake returning from its void routine is not proof of firmware acceptance.
- Creating/registering audio interface services is not proof that endpoints have been opened or that audio is streaming.
- Engine creation/registration is not proof of clock lock or LED state.

The physical LED outcome remains a separate observable readiness criterion. We must locate any explicit LED-related operation or determine from the original working Mavericks runtime which initialisation stage changes the indicators. Do not infer that engine registration necessarily illuminates them.

## 6. Next static-only tasks

1. Inspect the `RayEngine` vtable symbol and relocation entries around the `+0xcf0` slot; calculate the address point using the Itanium two-entry prefix.
2. Confirm whether the slot resolves to `CreateAudioInterfaceServices()` at `0x7b08`; if not, resolve its actual target and callers.
3. Recover the complete instruction-level branch/return behaviour of `RayEngine::initHardware()` from `0xb64c`, including which final configuration calls are made only after each preceding success.
4. Trace `CreateStreams()` and `CreateControls()` only far enough to identify any additional pre-stream hardware requests or required interface/alternate-setting operations. Do not let detailed audio transport analysis displace the boot task.
5. Search all callers of `UsbResetDevice()` (`0x526e`) and `UsbReEnumerateDevice()` (`0x5290`) to prove whether they are limited to error/power/teardown paths. Existing notes say they are not called by the successful `initHardware()` path, but the complete caller map remains open.
6. Search the original binary's strings, symbols, relocations and USB-control callsites for LED-specific state or requests. Absence of an obvious string is not proof that no LED operation exists.
7. Reconcile the Mavericks one-byte request with the distinct Linux 18-byte boot-status request using source evidence only. Do not combine or replay them.

## 7. Hardware safety boundary

This note authorises no live USB action. Do not send another `0xc0/0x85` request, change configuration or alternate settings, reset/re-enumerate, stop `usbaudiod`, seize interfaces, or change SIP/security. The earlier bounded poll ended with `kIOReturnNoDevice` and a changed USB session identity. Any later hardware test requires a reviewed exact request sequence, expected response, timeout/stop conditions, a recovery plan, and the user's explicit approval.

## Evidence sources already in this repository

- `research/milestone-1-usb-startup-2026-12-07.md`
- `research/usb-interface-lifecycle.md`
- `research/firmware-handshake.md`
- `research/reverse-engineering-progress-2026-11-26.md`
- `research/driver-architecture.md`
- `research/legacy-audio-transport-2026-11-23.md`

The proprietary original binary and full disassembly remain private. This note contains interpreted findings and addresses only.


## Superseding findings — 15 December

The `+0xcf0` target is no longer a candidate: exact vtable bytes prove it is `MaudioShDrRayUsbEngine::CreateAudioInterfaceServices()` at `0x7b08`. See `research/rayengine-initHardware-cf0-vtable-resolution-2026-12-15.md`. The subsequent configuration path is also resolved through `CommonConfigureSteps`; see `research/first-hardware-configuration-altsetting-and-samplerate-2026-12-15.md`. The standard Mbox 2 default is Internal clock / AC3 off, alt 3, with interfaces 2, 4 and 5 enabled; see `research/standard-mbox2-default-altsetting-and-interface-selection-2026-12-15.md`. The next unresolved targets are the full `kAltInfo` field mapping, the exact default alt-3 endpoint profile, any vendor-specific LED-related operation, and modern ordinary interface ownership.
