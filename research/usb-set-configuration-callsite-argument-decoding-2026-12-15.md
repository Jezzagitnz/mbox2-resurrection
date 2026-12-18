# Addendum — argument-level decoding of UsbSetConfiguration (15 December 2026)

This addendum records the instruction-level evidence recovered from the user's prior private terminal capture. It sharpens, but does not replace, the provisional method mapping in [the wrapper resolution note](usb-set-configuration-wrapper-static-resolution-2026-12-15.md).

## Exact call-site evidence

The relevant saved instructions in `UsbSetConfiguration` are:

| Address | Instruction-level observation |
|---|---|
| `0x5148` | indirect call through provider vtable `+0x5d0`; receiver in `rdi`, Mbox device object in `rsi`, `edx=0`, `ecx=0` |
| `0x5154` | tests returned `al`; false skips configuration call |
| `0x516d` | indirect call through provider vtable `+0x8c0`; receiver in `rdi`, Mbox object in `rsi`, requested configuration in `edx`, Boolean in `ecx` |
| `0x5173` | saves returned `eax` as operation status |
| `0x5187` | indirect call through provider vtable `+0x5e0`; `esi=0` |
| `0x518d` | tests whether returned `al` equals 1 |
| `0x51a0` | conditionally calls provider vtable `+0x5d8`; Mbox object in `rsi`, `edx=0` |

The wrapper's startup invocation passes configuration byte 1 and Boolean false.

## Method mapping from signatures

The argument pattern at `+0x8c0` matches the documented virtual method:

`IOUSBDevice::SetConfiguration(IOService *forClient, UInt8 configValue, bool startInterfaceMatching)`.

The other three calls match the documented `IOService` methods:

- `open(IOService *forClient, IOOptionBits options, void *arg)` — returns bool; observed call passes client, 0, 0.
- `isOpen(const IOService *forClient)` — returns bool; observed call passes null.
- `close(IOService *forClient, IOOptionBits options)` — void; observed call passes client, 0.

This is a high-confidence signature/control-flow match. It is not yet an exact symbol/relocation proof that these four numeric slots in the 10.3.9f4 binary resolve to those exact implementations. The dynamic provider class and Mavericks vtable/relocation data must still be checked before upgrading the mapping to confirmed.

## Reconstructed sequence and important implication

The original wrapper therefore appears to:

1. open the USB device normally for the Mbox driver client (options zero; no seize flag);
2. if the open succeeds, call SetConfiguration with configuration 1 and `startInterfaceMatching=false`;
3. save the SetConfiguration IOReturn;
4. test whether the device is open by any client;
5. if open, close it for the Mbox client;
6. return the saved status.

This explains why the original configuration step is a coordinated kernel ownership operation, not simply an unconditional control request. It also explains why we must not casually replay it in modern user space: Apple's API documentation says SetConfiguration requires an open device and destroys/recreates the associated IOUSBInterface objects. On the modern machine, interfaces 1–5 have been observed owned by `usbaudiod`, and the device is already at configuration 1.

No live USB operation is authorised or proposed.

## Apple references

- `IOUSBDevice::SetConfiguration` declaration and semantics: https://github.com/apple-oss-distributions/IOUSBFamily/blob/main/IOUSBFamily/Headers/IOUSBDevice.h
- `IOService::open`, `close`, and `isOpen` declarations: https://github.com/apple/darwin-xnu/blob/main/iokit/IOKit/IOService.h
- API documentation: https://developer.apple.com/documentation/kernel/ioservice/1810450-open
- API documentation: https://developer.apple.com/documentation/kernel/ioservice/1810209-isopen
- API documentation: https://developer.apple.com/documentation/kernel/ioservice/1809831-close

## Remaining verification

The next read-only check is the exact Mavericks IOUSBDevice/IOService vtable and relocation data covering slots `+0x5d0`, `+0x5d8`, `+0x5e0`, and `+0x8c0`, using the correct Itanium address point and confirming the provider object's dynamic class. Then resolve the iterator and interface operations used by `UsbRematchInterface`.

Do not infer the modern user-space equivalent from the old kernel call. No SET_CONFIGURATION, reset, re-enumeration, interface claim, or further vendor request is authorised by this addendum.
