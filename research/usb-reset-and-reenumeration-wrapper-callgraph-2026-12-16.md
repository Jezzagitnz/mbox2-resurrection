# Original Mbox 2 reset and re-enumeration wrappers: call-graph audit

**Date:** 16 December 2026  
**Target:** Standard Digidesign Mbox 2, original Mavericks 10.9.5 x86_64 driver 10.3.9f4 / 10.3.9.12  
**Binary SHA-256:** `7dd2fb0d19b80aa3615aa72866c00a98345fbc6e3e375e70d9cbca6411539f9d`  
**Method:** Static disassembly and call-site scan, cross-checked against Apple IOUSBFamily API declarations/documentation. No hardware operations.

## 1. Wrapper identities

The original device class contains two small provider-forwarding wrappers:

| Driver wrapper | Address | Provider vtable offset | Argument shape | Best-supported API identity |
|---|---:|---:|---|---|
| `UsbResetDevice()` | `0x526e` | `+0x8b8` | provider receiver only; tail-call | `IOUSBDevice::ResetDevice()` |
| `UsbReEnumerateDevice()` | `0x5290` | `+0x990` | provider receiver plus `options=0`; tail-call | `IOUSBDevice::ReEnumerateDevice(UInt32)` |

The wrapper bodies load the provider pointer from the device object's `+0xe0` field. If it is absent, they return an error. Otherwise they dispatch directly through the provider vtable. The re-enumeration wrapper explicitly clears the options argument before dispatch.

These identities are strong signature/role matches: the reset method takes no explicit argument, while the re-enumeration method accepts a 32-bit options value. The provider is the same USB-device provider used by the already-resolved `FindNextInterface`, product/revision and control-request calls. The offsets have not yet been independently re-derived from a complete symbolised 10.9.5 IOUSBDevice vtable dump, so the note records the API identities as high-confidence mappings rather than claiming fresh byte-for-byte vtable proof.

## 2. Apple API semantics

Apple documents the two operations as materially different:

- **ResetDevice:** issues a USB reset and returns the device to the addressed, unconfigured state. On a composite device, AppleUSBComposite may automatically reconfigure it. The IOUSBLib contract also states that ResetDevice does not itself re-enumerate the device or refresh cached descriptor values.
- **ReEnumerateDevice:** asks the hub to reset the port. The IOUSBDevice object and child interface/driver objects are terminated, then the device is fully enumerated again as if unplugged and reconnected.

These are disruptive lifecycle operations, not ordinary recovery reads. In particular, re-enumeration invalidates previously obtained device/interface service references.

## 3. Call-site result

The full static call-site scan recorded for this binary found **no direct call sites** to either local wrapper address:

- no direct calls to `UsbResetDevice()` at `0x526e`;
- no direct calls to `UsbReEnumerateDevice()` at `0x5290`.

This is consistent with the already reconstructed normal startup path: `UsbSetConfiguration(1, false)` → AudioControl interface discovery and revision read → `UsbRematchInterface(0)` → `UsbRematchInterface(6)` → one-byte firmware polling routine returns → `RayDevice::CreateAudioEngines()`.

Neither reset wrapper appears in that confirmed path. The scan does not rule out indirect invocation through an external client, a method pointer not represented by a direct call, or behaviour in another driver build. It does establish that these wrappers are not direct steps in the normal path reconstructed from this binary.

## 4. Important false friend: the underrun “reset” message

The string “Too many USB underruns, must reset” is not a call to either device wrapper. The AdaptiveRead underrun handler routes to `SetSampleRateFromUsbFrameListHandler()`, which schedules an external sample-rate update and may reconfigure the engine's sample rate. It does not invoke the provider's device ResetDevice or ReEnumerateDevice method.

This is a streaming-time sample-rate resynchronisation path, separate from boot and separate from physical USB reset/re-enumeration.

## 5. Consequence for the boot model and modern implementation

The boot model must not include either wrapper. The successful legacy startup path has no evidence of a USB device reset or re-enumeration step. The two wrappers remain documented as available lifecycle helpers whose direct call sites were not found in this binary.

For the modern user-space implementation:

- do not add reset or re-enumeration as a generic retry after a failed firmware poll or failed interface open;
- do not use them to resolve `usbaudiod` ownership;
- do not re-enumerate to recover a changed service/session identity;
- preserve the existing hard-stop behaviour on `kIOReturnExclusiveAccess`, `kIOReturnNoDevice`, or unexpected transfer outcomes until a separately reviewed and explicitly approved test plan exists.

No reset, re-enumeration, configuration change, alternate-setting change, interface seizure, `usbaudiod` manipulation, or live USB request was performed.

## Sources

- Apple IOUSBDevice ResetDevice API: https://developer.apple.com/documentation/kernel/iousbdevice/1811205-resetdevice
- Apple IOUSBDevice ReEnumerateDevice API: https://developer.apple.com/documentation/kernel/iousbdevice/1811132-reenumeratedevice
- Apple IOUSBDevice SetConfiguration API (for contrast): https://developer.apple.com/documentation/kernel/iousbdevice/1811340-setconfiguration
- Apple IOUSBFamily IOUSBLib header: https://github.com/apple-oss-distributions/IOUSBFamily/blob/main/IOUSBFamily/Headers/IOUSBLib.h
- Existing project evidence: `research/firmware-handshake.md`; `research/device-reset-vs-underrun-sample-rate-recovery-2026-12-15.md`; `research/reconstructed-standard-mbox2-boot-sequence-2026-12-15.md`.

Public note contains interpreted findings only; no proprietary binary or raw disassembly is included.
