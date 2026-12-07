# Mbox 2 USB interface lifecycle research

**Date:** 5 November 2026  
**Reference binary:** Mavericks `DigidesignMbox2.kext`, x86_64  
**Status:** Static disassembly and version-matched vtable analysis, plus the limited Build 2/Build 3 control-transfer observations in [the Milestone 1 runtime note](milestone-1-usb-startup-2026-12-07.md). Full `initHardware` reproduction is not established.

## Scope

This note records the USB interface wrapper and device-rematching work completed on 5 November. Addresses are specific to the inspected binary and must not be assumed stable across driver builds.

## Wrapper object and interface ownership

The class `MaudioShDrRayUsbInterface` contains these relevant methods:

| Method | Address |
|---|---:|
| `GetInterface() const` | `0x2150` |
| `SetInterface(IOUSBInterface*)` | `0x215e` |
| `SetAlternateInterface(unsigned int)` | `0x22a2` |

`SetInterface()` stores the supplied interface pointer at object offset `+0x88`. When replacing an existing pointer it calls the old object's vtable slot at byte offset `0x28`, then calls slot `0x20` on the new object before storing it. The IOUSBInterface vtable relocations identify these inherited slots as `OSObject::release()` and `OSObject::retain()`, respectively. This confirms the wrapper retains the new interface and releases the old one.

The method also resets state fields at offsets `+0x114`, `+0x118`, `+0x11c` and `+0x11e`.

## Alternate-interface operation

`SetAlternateInterface()` first releases an object held at `+0xc0`, obtains the interface pointer at `+0x88`, then calls interface vtable slots at byte offsets `0x5d0`, `0x890` and `0x5d8`. The middle call receives the requested alternate-setting number; the first and final calls receive zero-valued arguments. The return value from the middle operation is preserved and returned.

The call sequence is structurally consistent with an interface access/open, alternate-setting change and close/release sequence. The exact method names for these virtual slots have **not** yet been established, so this interpretation remains provisional.

## Device initialisation and interface rematching

The device initialisation path calls:

1. `UsbSetConfiguration(1, false)`
2. `UsbRematchInterface(0)`
3. `UsbRematchInterface(6)`
4. `FirmwareHandshake(false)` on the relevant startup branches
5. The device-level `CreateAudioEngines()` entry point if the second rematch succeeds.

The method `UsbRematchInterface()` is at `0x51b2`. It obtains a provider pointer from `this+0xe0`, iterates interface-like objects using provider vtable slot `0x898`, compares a byte returned through object slot `0x8b0` with the requested interface number, and invokes object slot `0x5b0` with argument `2` when a match is found. It releases each candidate object through slot `0x28`.

Observed return paths include `0xe00002c2` when the provider is absent and `0xe00002f0` when no matching interface is found. A match returns zero.

The Mavericks 10.9.5 `IOUSBFamily` vtables resolve these calls: provider slot `+0x898` is `IOUSBDevice::FindNextInterface`; candidate slot `+0x8b0` is `IOUSBInterface::GetInterfaceNumber`; candidate slot `+0x5b0` is `IOService::registerService(unsigned int)`. The argument `2` is `kIOServiceSynchronous`, which runs matching/notification synchronously. This is service registration, not an alternate-setting change or direct USB control request.

## IOUSBInterface vtable mapping

The symbol table places `vtable for IOUSBInterface` at `0x387a0`. Using the Itanium ABI two-entry prefix, the address point used for virtual-slot offsets is `0x387b0`.

Relocation entries inspected so far confirm:

| Byte offset from address point | Resolved target |
|---|---|
| `0x20` | `OSObject::retain()` |
| `0x28` | `OSObject::release()` |
| `0x5b0` | `IOService::registerService(unsigned int)` |
| `0x8b0` | `IOUSBInterface::GetInterfaceNumber()` |

The rematcher's provider-side `+0x898` slot resolves to `IOUSBDevice::FindNextInterface(IOUSBInterface *, IOUSBFindInterfaceRequest *)`. The corresponding interface-vtable addresses are:

| Slot offset | Vtable address |
|---|---:|
| `0x5b0` | `0x38d60` |
| `0x5d0` | `0x38d80` |
| `0x5d8` | `0x38d88` |
| `0x890` | `0x39040` |
| `0x8b0` | `0x39060` |

The `SetAlternateInterface()` helper described above is separate from this matching loop. The device startup sequence also calls `UsbSetConfiguration(1, false)` before the rematches; see [Milestone 1 USB startup and runtime trace](milestone-1-usb-startup-2026-12-07.md).

## Evidence and limitations

**Confirmed from the inspected binary and relocation data:**
- The wrapper stores its `IOUSBInterface*` at `+0x88`.
- The wrapper uses the inherited retain/release slots at `0x20` and `0x28`.
- `SetAlternateInterface()` calls slots `0x5d0`, `0x890` and `0x5d8` in that order.
- Initialisation attempts to rematch interface numbers 0 and 6.
- The rematching loop uses provider slot `0x898`, candidate slots `0x8b0` and `0x5b0`, and releases candidates.

**Still unresolved:**
- Exact names and signatures for the separate `SetAlternateInterface()` helper's slots at `0x5d0`, `0x5d8` and `0x890`.
- The complete relationship between interface rematching, firmware handshake, and audio-engine creation across hardware revisions.

These findings do not establish that the original kernel driver's full initialization succeeds on modern macOS or that audio streaming has started.


## 6 November 2026 update — concrete device vtable resolution

The `initHardware()` virtual calls have now been resolved against the derived `RayDevice` vtable rather than inferred from the base class. The vtable symbol is at `0x272e0`; accounting for the 16-byte Itanium ABI prefix gives address point `0x272f0`.

| Device-object virtual slot | Target | Resolved method |
|---|---:|---|
| `+0xa38` | `0x51b2` | `MaudioShDrRayUsbDevice::UsbRematchInterface(unsigned char)` |
| `+0xa20` | `0xc9ca` | `RayDevice::CreateAudioEngines()` |

The startup path's calls with arguments 0 and 6 are therefore two requests to rematch USB interfaces, not calls to audio-engine creation. The later `+0xa20` call is the derived audio-engine creation method. The base-class vtable has a stub at the corresponding `+0xa20` slot (`0x547a`), which is why using only the base-class table would have produced the wrong conclusion.

This is a static call-target resolution. Whether each rematch succeeds at runtime, and what interface 0 versus interface 6 represents on the physical device, remain open questions.
