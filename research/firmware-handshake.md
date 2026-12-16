# Firmware handshake investigation

## Purpose

The original Mavericks Mbox 2 driver contains device-startup and firmware-handshake routines. Understanding this sequence is likely to be essential before a modern implementation can initialise the hardware reliably.

This document records current disassembly findings and separates confirmed instruction-level observations from interpretations and unanswered questions.

## Identified code

The following locations were identified in the inspected x86_64 Mavericks driver:

| Item | Address |
|---|---:|
| `MaudioShDrRayUsbDevice::start` | `0x4d18` |
| `MaudioShDrRayUsbDevice::RayDeviceType` | `0x4d70` |
| `MaudioShDrRayUsbDevice::initHardware` | `0x4da4` |
| `MaudioShDrRayUsbDevice::FirmwareHandshake` | `0x4fc6` |
| `MaudioShDrRayUsbDevice::performPowerStateChange` | `0x505c` |
| `MaudioShDrRayUsbDevice::performStop` | `0x506e` |
| `MaudioShDrRayUsbDevice::GetUsbDevice` | `0x50a8` |
| `MaudioShDrRayUsbDevice::UsbGetFrameNumber` | `0x50cc` |
| `MaudioShDrRayUsbDevice::UsbSetConfiguration` | `0x5118` |
| `MaudioShDrRayUsbDevice::UsbRematchInterface` | `0x51b2` |
| `MaudioShDrRayUsbDevice::UsbResetDevice` | `0x526e` |
| `MaudioShDrRayUsbDevice::UsbReEnumerateDevice` | `0x5290` |
| `HandleDigiHandshakeProperty` | `0x9f00` |
| `DigiHandshake::Do` | `0x9f66` |
| Stage 1 helper | `0xa174` |
| Stage 4 helper | `0xa1a8` |
| Stage 2 helper | `0xa1da` |
| Stage 3 helper | `0xa1e6` |

The `DigiHandshake::Do` routine compares its stage value with 4, consistent with five possible stage values (0–4). The related property handler checks a property named `LatencyProfiler`. The exact operations performed by each stage remain to be mapped.

## Device startup path: initHardware

The disassembly of `MaudioShDrRayUsbDevice::initHardware()` at `0x4da4` shows the following sequence:

1. Calls a method through the device object's vtable.
2. Reads the USB provider pointer from object offset `+0xe0`; if absent, follows an error path.
3. Calls a provider virtual method at vtable byte offset `0x8f8` and compares the returned value with `0x4000`, the Academic product ID.
4. Selects model-identification strings for the Academic, Mini, Micro or standard Mbox 2 variants. The Mini and Micro cases are selected from a further provider method result.
5. Publishes model/manufacturer-related properties through virtual calls on the device object.
6. Calls a device virtual method at offset `0xa30` with arguments `1, 0`; its result controls the subsequent path.
7. Obtains a USB-related object through provider vtable offset `0x898`, using selector/index `0` and an initial state value.
8. If that object is returned, invokes its vtable method at offset `0x20`.
9. Looks up the `bcdDevice` property on the returned object, converts it through an `OSNumber` path, and stores the resulting value at object offset `+0xf8`.
10. Calls a device virtual method at offset `0xa38` with argument `0`. Depending on its result, the code may call the same method with argument `6`, then invokes `FirmwareHandshake(false)`.
11. On the successful path following the handshake, invokes another device virtual method at offset `0xa20`.

The virtual method identities have now been resolved against the concrete `RayDevice` vtable. The Itanium ABI vtable address point is 16 bytes after the vtable symbol. For `RayDevice`, the symbol is at `0x272e0` and the address point is `0x272f0`; therefore the call at vtable byte offset `0xa38` targets `UsbRematchInterface(unsigned char)` at `0x51b2`, while offset `0xa20` targets the `RayDevice::CreateAudioEngines()` override at `0xc9ca`. The calls in `initHardware()` with arguments 0 and 6 are consequently interface-rematching attempts, followed by the firmware handshake and (on the successful path) audio-engine creation. The earlier `0xa30` call is a separate operation and remains to be identified.

## FirmwareHandshake: confirmed USB request

The routine `FirmwareHandshake(bool)` at `0x4fc6` constructs a vendor-specific USB control request with these fields:

| Field | Value |
|---|---:|
| `bmRequestType` | `0xC0` |
| `bRequest` | `0x85` |
| `wValue` | Boolean argument + 1 |
| `wIndex` | `0x0001` |
| `wLength` | `1` |
| Response length | 1 byte |

The request is submitted through the USB provider's virtual method at vtable byte offset `0x938`. The response byte is initialised to zero before the request.

If the transfer succeeds and the response byte equals `1`, the routine sleeps for 300 ms and retries. The loop allows up to 30 retries after the initial request. A transfer error or a response other than `1` exits the polling loop.

This establishes the request fields and polling behaviour of this particular Mavericks driver routine. It does not, by itself, establish the semantic meaning of every response value or prove that this is the only firmware-readiness protocol used by the device.

## USB lifecycle helper methods

The device class contains several USB lifecycle wrappers:

### UsbSetConfiguration

At `0x5118`, this method checks the provider pointer and then coordinates several provider virtual calls:

- `+0x5d0` as a preparation step;
- `+0x8c0` with the requested configuration byte and Boolean argument;
- `+0x5e0` to inspect a subsequent state;
- conditionally `+0x5d8` with argument zero.

It returns operation status and has explicit error paths. This is a coordinated operation, not yet proven to be a direct one-to-one wrapper around a single USB API call.

### UsbRematchInterface

At `0x51b2`, this method obtains an iterator-like object through provider vtable offset `+0x898`, walks returned objects using their vtable method at `+0x20`, obtains an interface number through provider vtable offset `+0x8b0`, and compares it with the requested interface number. On a match it invokes another virtual method at offset `+0x5b0` with argument `2`. It releases objects through vtable offset `+0x28` and continues iteration.

This is consistent with interface lookup/rematching behaviour, but the exact provider and interface method identities remain unconfirmed.

### UsbResetDevice and UsbReEnumerateDevice

- `UsbResetDevice` at `0x526e` calls provider vtable offset `+0x8b8`.
- `UsbReEnumerateDevice` at `0x5290` calls provider vtable offset `+0x990` with argument zero.

The exact underlying IOKit method names and the circumstances in which these helpers are called remain to be identified.

## Vtable investigation status

The symbol table places the `MaudioShDrRayUsbDevice` vtable at `0x20ee0`; its Itanium ABI address point is `0x20ef0`. The base-class slot at `+0xa20` resolves to the stub `CreateAudioEngines()` at `0x547a`, while `+0xa38` resolves to `UsbRematchInterface()` at `0x51b2`.

The concrete `RayDevice` vtable symbol is at `0x272e0`, with address point `0x272f0`. Its corresponding `+0xa20` slot points to `RayDevice::CreateAudioEngines()` at `0xc9ca`, overriding the base stub. Its `+0xa38` slot points to `UsbRematchInterface()` at `0x51b2`. This resolves the relevant virtual calls in `initHardware()` without relying on the base-class table alone.

## Comparison with Linux boot quirk

The Linux Mbox 2 boot quirk uses the same request type and request code (`0xC0 / 0x85`) but a different request shape:

| Field | Linux boot quirk |
|---|---:|
| `bmRequestType` | `0xC0` |
| `bRequest` | `0x85` |
| `wValue` | `0x0001` |
| `wIndex` | `0x0000` |
| `wLength` | `0x0012` (18 bytes) |
| Poll interval | 500 ms |
| Maximum attempts | 10 |
| Response byte 0 | `0x02` ready; `0x01` loading |

The Linux path also checks that the configuration descriptor total length is 646 bytes before applying the boot quirk. It then rereads the device descriptor, resets USB configuration and performs additional 48 kHz / 24-bit setup requests.

**Do not conflate the Linux 18-byte boot-status exchange with the Mavericks driver's one-byte `FirmwareHandshake` request.** The common request type and code are notable, but their indices, lengths, response formats and polling behaviour differ.

## Current interpretation

The Mavericks driver has a device startup path that identifies the product variant, obtains a USB-related object, reads the device revision, invokes additional virtual methods and performs a one-byte firmware-related control request with retry behaviour. The separately named `DigiHandshake::Do` routine is not a second USB boot protocol: static inspection shows it is an arithmetic/property calculation behind the `LatencyProfiler` property handler. See `research/digihandshake-latencyprofiler-is-not-usb-boot-2026-12-15.md`.

## Important unanswered questions

- What broader firmware state does response byte `1` represent beyond being the explicit retry condition?
- How does the Mavericks request relate to the Linux 18-byte boot-status protocol?
- What is the runtime meaning of the `LatencyProfiler` property result, and who queries it?
- At what point is the device ready for audio-engine creation and streaming?
- Are the same sequences used for every Mbox 2 hardware and firmware revision?

The legacy utility's green “locked” indicator must not currently be described as proof of S/PDIF clock lock. Its exact meaning remains an open question.

## Next steps

1. Decode the device and provider vtables, including relocation information, before assigning method names.
2. Resolve the virtual calls in `initHardware()`.
3. Trace callers of the USB lifecycle helper methods.
4. Examine each `DigiHandshake::Do` stage helper and its callers.
5. Map the resulting operations to runtime behaviour on the known-working Mavericks reference system.
6. Record the exact binary version and hash alongside any conclusions.


## 6 November 2026 update — resolved device vtable calls

The `RayDevice` vtable dump and symbol table establish the concrete targets of two calls made by `initHardware()`:

| Virtual slot | `RayDevice` target | Meaning |
|---|---:|---|
| `+0xa38` | `0x51b2` | `UsbRematchInterface(unsigned char)` |
| `+0xa20` | `0xc9ca` | `RayDevice::CreateAudioEngines()` |

The Itanium ABI address point is 16 bytes after the vtable symbol. `RayDevice`'s vtable symbol is `0x272e0`, address point `0x272f0`; the two slots are therefore at `0x27d28` and `0x27d10`, respectively. The base class has a stub `CreateAudioEngines()` at `0x547a`, but the derived `RayDevice` overrides it at `0xc9ca`.

This confirms that `initHardware()` attempts to rematch USB interface numbers 0 and 6 through the same virtual method, performs `FirmwareHandshake(false)` on the relevant path, and calls the concrete audio-engine creation override after successful setup. The `+0xa30` operation and the relevant provider/interface vtable targets are resolved in the 7 December update above. The limited modern-macOS test results are recorded separately; they do not prove the original kernel driver's full initialization succeeded.

## 7 December 2026 update — Milestone 1 startup and runtime trace

The `+0xa30` device-object call is `UsbSetConfiguration(1, false)`. The version-matched Mavericks `IOUSBFamily` vtables resolve the rematcher's provider `+0x898` to `IOUSBDevice::FindNextInterface`, candidate `+0x8b0` to `IOUSBInterface::GetInterfaceNumber`, and candidate `+0x5b0` to `IOService::registerService(2)` (`kIOServiceSynchronous`). This last operation is service matching, not an alternate-setting change. The order is configuration, AudioControl-interface discovery and `bcdDevice`, rematch 0, rematch 6, handshake, then audio-engine creation on the successful branch.

On modern macOS, the device was already on configuration 1 and interface 6 was registered/matched, so the runtime check did not resend `SET_CONFIGURATION` or manually call the kernel-only registration method. Build 2's single `0xc0/0x85` request returned status 0, one byte `0x01`. Build 3's original-style poll stopped on attempt 3 with `kIOReturnNoDevice` (`0xe00002c0`); macOS still showed the device and interface 6 registered/matched, but the USB `sessionID` had changed. No reset/re-enumeration request was sent. Details and limitations are recorded in [the Milestone 1 runtime note](milestone-1-usb-startup-2026-12-07.md).


## 16 December 2026 update — Linux boot-status cross-check and protocol model

The Linux USB-audio quirk uses a distinct 18-byte request with `wIndex=0`, expecting response byte `0x01` for loading and `0x02` for ready. It polls every 500 ms for up to ten attempts after checking that the configuration descriptor total length is 646 bytes. After ready, Linux rereads the device descriptor, resets the USB configuration, and applies its Mbox-specific 48-kHz/24-bit setup sequence.

Do not conflate this exchange with the Mavericks one-byte request above. The Mavericks routine uses `wIndex=1`, `wLength=1`, retries on `0x01`, waits 300 ms, and allows up to 30 retries. Its return type is void; a non-`0x01` byte ends the loop but is not an explicit acceptance result.

A community firmware-update investigation reports that one device at firmware 1.24 stayed at Linux response `0x01`, while after updating to 1.43 it reached `0x02` and enumerated as a 24-bit/48-kHz audio device. The same author adds an uncertain footnote suggesting a 1.38-and-later threshold. The user's reported firmware 1.38 therefore remains an open variable; no conclusion should be drawn until independently verified.

The pure protocol layer now models the Linux poll outcomes and the 646-byte descriptor gate separately from the Mavericks classifier. CI protocol tests passed for this change. See `research/linux-boot-firmware-version-and-tusb3200-crosscheck-2026-12-16.md` and `research/mavericks-handshake-response-classification-2026-12-15.md`.

No further USB request or hardware operation was performed or authorised.


## 16 December 2026 — request-pair correction and modern macOS implication

A parameter-order audit of Linux `snd_usb_ctl_msg()` corrected the earlier comparison: Linux's Mbox boot poll is `bmRequestType=0xC0`, `bRequest=0x85`, `wValue=1`, `wIndex=0`, `wLength=18`. The Linux helper takes `request` before `requesttype`; it is incorrect to read its arguments as bmRequestType 0x85 / bRequest 0xc0.

This is the same request-type/request pair as the Mavericks `FirmwareHandshake(bool)` routine, which uses `wIndex=1` and `wLength=1`. The shared pair suggests related device-specific boot/status operations, but the index and length differences, plus the differing response logic, prevent us from treating them as interchangeable. The outstanding static question is what the device selects with `wIndex=0` versus `wIndex=1`, and whether the one-byte Mac routine runs after the Linux-style boot-ready stage.

The modern macOS observation is relevant: AudioStreaming interfaces 2–5 exist and have `usbaudiod` clients, but the queried interface objects are all at alternate setting 0 and Core Audio reports no valid formats or channels. Linux performs a device-specific boot-ready poll before resetting configuration and setting sample rates. This makes an incomplete device boot state a plausible explanation for the empty Apple audio inventory, but it remains a hypothesis—not a confirmed diagnosis.

No new USB request, configuration reset, interface operation, or hardware test was performed. The previously recorded runtime poll failure remains a stop condition until a separately reviewed and approved plan exists.
