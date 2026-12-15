# RayEngine +0xcf0 resolution — interface-service creation is confirmed (15 December 2026)

## Finding

The unresolved virtual call in `RayEngine::initHardware()` is now resolved directly against the original binary's vtable bytes:

**`RayEngine::initHardware()` calls `MaudioShDrRayUsbEngine::CreateAudioInterfaceServices()` through vtable slot `+0xcf0`.**

This is no longer a positional inference.

## Exact binary identity

The private static audit of `DigidesignMbox2-original.zip` extracted the x86_64 kext executable and verified:

- SHA-256: `7dd2fb0d19b80aa3615aa72866c00a98345fbc6e3e375e70d9cbca6411539f9d`
- This matches the previously recorded Mavericks 10.9.5 reference binary.
- The executable was only inspected by `file`, `nm`, and `otool`; it was not run or loaded.
- No USB device was accessed.

The private archive remains separate from the public project. The generated artifact contains selected vtable bytes, symbols and a narrow function excerpt, not the executable or full disassembly.

## Vtable proof

The Itanium ABI vtable address point is 16 bytes after the vtable symbol.

| Vtable | Symbol address | Address point | Slot address for `+0xcf0` |
|---|---:|---:|---:|
| `MaudioShDrRayUsbEngine` | `0x22560` | `0x22570` | `0x23260` |
| `RayEngine` | `0x264b0` | `0x264c0` | `0x271b0` |

At both slot addresses, the raw little-endian vtable bytes are:

`08 7b 00 00 00 00 00 00`

This is the 64-bit function address `0x7b08`.

The symbol table identifies address `0x7b08` as:

`MaudioShDrRayUsbEngine::CreateAudioInterfaceServices()`

The relocation listing independently classifies both vtable entries as pointers into `(__TEXT,__text)`. The direct target is therefore established by the vtable contents and the exact-build symbol table.

## Call-site and status semantics

In `RayEngine::initHardware()`:

- At `0xb71f`, the code calls the function pointer at `this->vtable + 0xcf0`.
- The engine object pointer is passed in `rdi`.
- The returned `eax` is saved in `ebx`.
- The code tests `ebx`; a nonzero result skips `CreateStreams()`.
- A zero result falls through to the direct call to `RayEngine::CreateStreams()` at `0xb86a`.

The target function at `0x7b08` returns zero when its interface-service loop completes successfully and `0xe00002bc` on the observed failure paths. The caller's zero/nonzero test therefore matches the target's status convention exactly.

## What CreateAudioInterfaceServices actually does

The target function:

1. Reads the engine's interface-provider reference at `this + 0x118`; null is an error.
2. Calls provider vtable slot `+0x680` and validates the returned object with `OSMetaClassBase::safeMetaCast`.
3. Reads the four-entry `kStreamInterface` table.
4. Iterates USB interface objects through provider slot `+0x898`.
5. Reads each candidate's interface number through candidate slot `+0x8b0`.
6. Matches the candidate against the four stream-interface records (interface numbers 2, 3, 4 and 5).
7. Calls `MaudioShDrRayUsbInterfaceService::withInterface(engine, IOUSBInterface*)` for each matching interface.
8. Adds each successfully created service to the engine-owned object at `this + 0x120` through its vtable slot `+0x1b8`.
9. Releases the temporary service reference.
10. Returns `0xe00002bc` if the provider, an interface or a service cannot be obtained; otherwise returns zero after the required records are processed.

The function itself uses interface-object enumeration and service-object construction/registration. The factory `withInterface` is a separate call whose internal side effects still need inspection; do not assume that it is a no-op or that it sends no USB requests until its body is decoded.

## Corrected engine startup sequence

The confirmed sequence in `RayEngine::initHardware()` is now:

1. Call superclass engine initialisation.
2. Identify the Mbox model from product/device state.
3. Set the audio stream sample-format byte order to Little Endian.
4. Call `MaudioShDrRayUsbEngine::CreateAudioInterfaceServices()` through `+0xcf0`.
5. Only if that method returns zero, call `RayEngine::CreateStreams()`.
6. Obtain/check the two expected `RayStream` objects and perform further stream/engine configuration.
7. Call `RayEngine::CreateControls()`.
8. Perform final engine configuration calls and return the success Boolean derived from the accumulated status.

This is a material clarification: the legacy engine first prepares service objects for the four AudioStreaming interfaces (2–5), then constructs stream objects from them. This is separate from the earlier device-level `UsbRematchInterface(0/6)` service-matching calls.

## What this does not prove

- It does not prove that the four interfaces are open, alternate settings are selected, endpoints are active, or data is moving.
- It does not prove that the Mbox firmware is ready or that any LED has changed.
- It does not identify the actual first hardware-changing operation inside `withInterface`, `CreateStreams`, or subsequent service methods.
- It does not make the old kernel `IOService`/engine design directly reusable from modern user space.
- It does not authorise any USB request, configuration change, alternate-setting change, reset, re-enumeration, seize, or stopping `usbaudiod`.

## Next static-only targets

1. Disassemble `MaudioShDrRayUsbInterfaceService::withInterface` and its constructor/initialisation callees.
2. Decode `RayEngine::CreateStreams()` at `0xb86a` and `CreateControls()` at `0xba68`.
3. Resolve the remaining `RayEngine::initHardware()` vtable slots used after `CreateStreams()` against the `RayEngine` vtable bytes.
4. Follow interface-service `start`, buffer finalisation, alternate-setting, and transfer methods to find the first real hardware operation and any firmware/LED effect.
5. Trace all callers of `UsbResetDevice()` and `UsbReEnumerateDevice()` to establish whether they are absent from normal startup and confined to error/power/teardown paths.
6. Keep the Mavericks one-byte handshake separate from Linux's 18-byte boot-status request until an exact protocol relationship is proven.

## Private audit provenance

The vtable data came from the private GitHub Actions artifact `mbox2-private-vtable-audit-v3`, generated on a macOS 15 runner from the user's private archive repository. The artifact expires after three days. The public repository contains only this interpreted finding, not the private binary or raw disassembly.
