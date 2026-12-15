# Original Mbox 2 UsbSetConfiguration: provider-call semantics

**Target:** Original full-size Digidesign Mbox 2, Mavericks x86_64 driver 10.3.9f4  
**Binary SHA-256:** `7dd2fb0d19b80aa3615aa72866c00a98345fbc6e3e375e70d9cbca6411539f9d`  
**Status:** Static call-signature analysis cross-checked against Apple's IOUSBFamily headers and API documentation. No hardware operation was performed.

## New identification: the configuration call

The original device wrapper `UsbSetConfiguration(UInt8, bool)` at `0x5118` calls provider vtable slot `+0x8c0` with these arguments:

- provider object as `this`;
- the Mbox driver device object as `forClient`;
- the requested configuration byte;
- the Boolean argument.

This signature and argument order match Apple's `IOUSBDevice::SetConfiguration(IOService *forClient, UInt8 configValue, bool startInterfaceMatching)` method. The `initHardware()` call supplies configuration value `1` and Boolean `false`. The strongest interpretation is therefore:

`IOUSBDevice::SetConfiguration(this, 1, false)`

The Boolean is the `startInterfaceMatching` argument, not a generic success flag. Apple's API documentation states that SetConfiguration requires the device to be open; if already configured, it frees the associated IOUSBInterface objects, then instantiates new interface objects. The `startInterfaceMatching` flag controls whether IOKit begins finding matching drivers for those new interface objects.

This gives a coherent reason for the old driver to perform its own explicit `UsbRematchInterface(0)` and `UsbRematchInterface(6)` calls after setting configuration with matching disabled. That relationship is a strong control-flow interpretation, not proof of the exact runtime state on every machine.

## Wrapper lifecycle around SetConfiguration

The disassembly of `UsbSetConfiguration()` at `0x5118` shows this sequence:

1. If the provider pointer is absent, return `0xe00002c0`.
2. Call provider slot `+0x5d0` with the Mbox driver object and zero options/argument. If the Boolean result is false, return `0xe00002cd`.
3. Call provider slot `+0x8c0` with the Mbox driver object, requested configuration and Boolean flag; preserve its IOReturn.
4. Call provider slot `+0x5e0` with a null client argument.
5. If that Boolean result is true, call provider slot `+0x5d8` with the Mbox driver object and zero options.
6. Return the preserved SetConfiguration status.

The argument shapes are consistent with an open / open-state-check / close lifecycle around SetConfiguration. The exact names for `+0x5d0`, `+0x5e0`, and `+0x5d8` remain provisional until the correct IOUSBDevice/IOService vtable mapping is confirmed. Do not label these slots as resolved methods yet.

## Why this matters for the modern design

- Configuration 1 is already the known descriptor configuration; the legacy call is not evidence that the modern implementation should repeat it.
- SetConfiguration can destroy and recreate interface service objects. It is not a harmless descriptor read or passive attach.
- The legacy driver deliberately passes `false` for automatic interface matching and then performs explicit interface-rematch operations.
- On modern macOS, interfaces 1–5 have previously been observed owned by `usbaudiod`. Replaying configuration changes could invalidate service references and disrupt the system audio stack.
- Therefore this is valuable for understanding the legacy boot sequence, but it is not permission or a recommendation to issue SetConfiguration on the modern machine.

## Evidence status

**High confidence:** `+0x8c0` is the IOUSBDevice SetConfiguration call, based on its exact argument shape and Apple's documented method signature.

**Strong interpretation:** `false` means `startInterfaceMatching=false`, explaining why explicit interface rematching follows.

**Not yet resolved:** exact identities of provider slots `+0x5d0`, `+0x5e0`, and `+0x5d8`; whether the legacy open/check/close sequence maps to IOService handle methods or another provider implementation; exact runtime effects on the Mbox 2's service tree.

## Sources

- Apple IOUSBDevice header: https://github.com/apple-oss-distributions/IOUSBFamily/blob/main/IOUSBFamily/Headers/IOUSBDevice.h
- Apple API reference for SetConfiguration: https://developer.apple.com/documentation/kernel/iousbdevice/1811340-setconfiguration

Public note contains paraphrased analysis only; no proprietary driver binary or raw disassembly is included.
