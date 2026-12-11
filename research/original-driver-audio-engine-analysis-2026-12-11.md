# Original Mbox 2 driver — USB engine and audio startup analysis

**Date:** 11 December 2026  
**Reference:** DigidesignMbox2.kext, Mavericks 10.9.5 (13F1911), x86_64  
**Method:** Read-only symbol and disassembly inspection using `nm`, `c++filt`, and `otool` over SSH to the Mavericks reference Mac.  
**Status:** Static findings only. No source or binary changes and no Mbox 2 hardware requests were made during this analysis.

## Scope

This note records the USB-engine and audio-streaming portions of the original driver examined on 11 December. It supplements, but does not replace, the separate Milestone 1 USB startup/handshake record.

## Engine configuration and stream coordination

### `MaudioShDrRayUsbEngine::SetConfiguration()` — `0x7028`

This is a retry wrapper around a virtual configuration operation at engine vtable offset `0xcb0`. The retry counter permits up to three calls and exits early when the operation returns zero. The wrapper itself does not reveal the underlying USB request.

### `MaudioShDrRayUsbEngine::DoSetConfiguration()` — `0x708a`

The routine marks an engine state byte at offset `0x15a`, checks its preference-data and USB-device pointers, and performs additional state-dependent virtual calls. It then processes two stream objects held at engine offsets `0xe0` and `0xd0`, calling the engine virtual at `0xc28` for each stream with its associated stream index and format data.

This is coordinated configuration of two stream objects. The exact meaning of all virtual calls and the full control flow after address `0x72b8` were not established in this session.

### `MaudioShDrRayUsbEngine::StartStreams()` — `0x7a14`

The routine initializes state fields at offsets `0x130`, `0x134`, `0x160`, and `0x168`, then iterates a stream collection at offset `0x128`. It checks that each item is a `MaudioShDrRayUsbStream`, calls stream vtable slot `0xa90`, and proceeds only for streams returning 1. For each selected stream it obtains a value through engine vtable slot `0xb48` and passes that value, together with the caller's argument, to stream vtable slot `0xb38`.

The semantic names of these virtual methods remain unresolved; this note does not assign them guessed meanings.

## Interface services and audio transfer

### Interface-service creation and recovery

The previously inspected `CreateAudioInterfaceServices()` routine at `0x7b08` obtains the USB device, iterates the driver's configured stream-interface list, matches interface numbers, creates `MaudioShDrRayUsbInterfaceService` wrappers, and stores them in the engine's service collection.

The corresponding constants are exported as:

- `MaudioShDrRayUsbEngine::kStreamInterface` at `0x1dab0`
- `MaudioShDrRayUsbEngine::kStreamInterfaceCount` at `0x1dae0`

Their actual stored values and count have **not** yet been extracted. Do not infer the original driver's interface-number list from these symbol addresses.

`ReacquireInterfaces()` at `0x7c4a` is recovery logic: it iterates available interfaces, obtains their interface numbers, finds the matching service through an engine virtual method at `0xd00`, and calls `MaudioShDrRayUsbInterfaceService::SetInterface()`.

### `MaudioShDrRayUsbInterfaceService::TransferAudio()` — `0x4228`

The wrapper obtains its underlying interface object from service offset `0x20`. It calls that object's vtable slot `0x8b0`, requires the returned byte to equal 1, and then forwards the sample pointer and two integer arguments through vtable slot `0x880`. If the object is absent or the check fails, it returns `0xe00002bc`.

The forwarding call is evidence that the service layer participates in audio transfer. The exact underlying transfer method, buffer contract, and endpoint/pipe behavior are not identified by this wrapper alone.

### Alternate-setting handling — `0x445e`

The service helper recognises two special request values:

- `0xff` maps to alternate setting 2.
- `0xfe` maps to alternate setting 1.

It avoids reapplying a setting already recorded at service offset `0x2c`. For other values, it queries the interface/descriptor side through vtable slot `0xd08` and checks the returned values against stored interface/alternate-setting state before applying the setting. The actual setting is forwarded to the underlying interface object's vtable slot `0x890`.

This is distinct from the earlier `UsbRematchInterface()` service-registration operation. It is alternate-setting control, not interface rematching.

## Timer callback mechanism

### `MaudioShDrRayUsbEngine::SetStartTimerCallback()` — `0x7f70`

The routine checks that a timer event source exists at engine offset `0x170` and that no callback is already installed at offset `0x160`. It stores the callback argument at `0x168`, stores the callback pointer at `0x160`, retains the timer event source through its vtable slot `0x150`, and schedules it through slot `0x1d0` using the supplied interval.

### Timer event callback — `0x6648`

The callback obtains the engine object, reads the callback pointer at `0x160`, and if present invokes it with the argument at `0x168`. If the callback returns nonzero, the timer event source is called through vtable slot `0x1d8` with that return value. Otherwise the event source is called through slot `0x158` and the stored callback pointer is cleared.

This establishes a callback-driven timer mechanism associated with stream startup. It does **not** establish that this timer is the firmware-handshake retry timer, nor does it identify which callback is installed for a particular startup path.

## Findings and limitations

Established by static inspection:

- The USB engine coordinates configuration of two stream objects.
- Stream startup selects eligible `MaudioShDrRayUsbStream` objects and invokes stream-level virtual methods.
- The engine creates service wrappers for a configured list of streaming interfaces and has a separate interface-reacquisition path.
- The interface-service layer contains an audio-transfer forwarding method and alternate-setting logic.
- A timer callback mechanism is explicitly named `SetStartTimerCallback` and is used by the engine's timer event source.

Not established:

- The actual values/count of `kStreamInterface`.
- The callback functions installed by `SetStartTimerCallback()` and their call sites.
- The exact implementation and USB transfer type used by the underlying `TransferAudio()` call.
- The complete `DoSetConfiguration()` path after `0x72b8`.
- Successful hardware initialization, active audio streaming, or modern-macOS runtime behavior.

## Next read-only analysis

1. Read the data at `0x1dab0` and `0x1dae0` to recover the stream-interface list and count.
2. Find all call sites of `SetStartTimerCallback()` and identify the callback function pointers supplied.
3. Resolve the underlying `TransferAudio()` virtual target and inspect its implementation and transfer mechanism.
4. Continue the remaining `DoSetConfiguration()` disassembly.

No hardware requests or repository-side application changes are part of these next static-analysis steps.
