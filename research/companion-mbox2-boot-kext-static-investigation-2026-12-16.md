# Companion DigidesignMbox2Boot.kext — static investigation

**Research date:** 17 December 2026  
**Reference system:** OS X Mavericks 10.9.5, build 13F1911  
**Evidence source:** Read-only metadata, symbol, string, and disassembly inspection on the user's Mavericks reference installation.  
**Scope:** Static analysis only. No kext was loaded, unloaded, modified or executed in this work.

## 1. Two separate kernel extensions

The Mavericks installation contains both:

| Bundle | Bundle identifier | Version | Binary size | SHA-256 |
|---|---|---:|---:|---|
| DigidesignMbox2.kext | com.digidesign.mbox2.driver | 10.3.9f4 | 434,424 bytes | 7dd2fb0d19b80aa3615aa72866c00a98345fbc6e3e375e70d9cbca6411539f9d |
| DigidesignMbox2Boot.kext | com.digidesign.mbox2.boot.driver | 10.3.5f211 | 62,160 bytes | ac9d81dd9fb403fe9598f1acff9c7b55d19660a1a077aed33e10035daaf908a2 |

Recorded paths:
- /System/Library/Extensions/DigidesignMbox2.kext/Contents/MacOS/DigidesignMbox2
- /System/Library/Extensions/DigidesignMbox2Boot.kext/Contents/MacOS/DigidesignMbox2Boot

## 2. Boot kext matching and binary identity

The companion bundle's Info.plist establishes:
- Bundle identifier: `com.digidesign.mbox2.boot.driver`
- Version: `10.3.5f211` (short version `10.3.5.211`)
- IOKit provider class: `IOUSBDevice`
- Driver class: `RayBootDriver`
- Standard personality: vendor 3514 (0x0DBA), product 12288 (0x3000)
- Academic personality: vendor 3514 (0x0DBA), product 16384 (0x4000)
- Declared dependencies include `com.apple.iokit.IOUSBFamily` 1.8.7 and kernel KPI libraries.

The executable is a universal Mach-O containing i386 and x86_64 slices. Its SHA-256 is `ac9d81dd9fb403fe9598f1acff9c7b55d19660a1a077aed33e10035daaf908a2`.

The x86_64 symbol table identifies the driver's principal implementation methods:
- `RayBootDriver::start(IOService*)` at 0x0c10
- `RayBootDriver::setProperties(OSObject*)` at 0x0c80
- constructors/destructors and metaclass support.

The imports include numerous generic IORegistryEntry / IOService property, attachment, and lifecycle methods. The displayed imports do not include obvious named USB control-transfer, pipe, interface, or firmware-download APIs. The string scan returns only `Boot`, `RayBootDriver`, and the bundle identifier among the searched USB/firmware-related terms.

**Evidence boundary:** absence of obvious named USB-transfer imports/strings is not proof that no transfer can occur indirectly or through a provider/vtable call. The method bodies have now been disassembled; the provider call is described below.

## 3. Relationship to Mbox2CS

Separately, Mbox2CS's `RayBootDriver` helper:
- finds the boot service in IORegistry using the `MAudioDriverType = Boot` property;
- constructs a property dictionary containing `MessageId`;
- sends that dictionary using `_IORegistryEntrySetCFProperties`;
- its `SendReenumerateMessage` method uses message ID 3.

This is evidence for a property-message-driven re-enumeration request. It is not evidence of firmware upload. The companion kext's `setProperties()` is the natural place to trace how that message is handled.

## 4. Disassembly of `RayBootDriver::start()` and `setProperties()`

Read-only x86_64 disassembly on Mavericks, addresses 0x0c10 and 0x0c80:

### `start(IOService*)` at 0x0c10

- Calls a property-setting method on `this` with key `MAudioDriverType` and value `Boot`.
- Calls the superclass `start(provider)` implementation and returns its Boolean result.

This directly establishes why the service is discoverable by Mbox2CS's `FindBootDriver`: the boot driver marks its registry entry with `MAudioDriverType = Boot` during startup.

### `setProperties(OSObject*)` at 0x0c80

- Rejects a null input and attempts a safe cast to an `OSDictionary`-compatible class.
- Retrieves the dictionary value for `MessageId`.
- Safely casts that value to an `OSNumber`-compatible class and reads its numeric value.
- Compares the value with 3.
- If the value is 3, obtains the driver's provider, safely casts it to the expected USB-device class, then makes an indirect virtual call with scalar argument 0.
- If the message is not 3, delegates to the superclass `setProperties` implementation. Invalid/null objects follow the observed error path.

Combined with Mbox2CS's `SendReenumerateMessage` constructing `MessageId = 3`, this is strong evidence that message 3 invokes a USB-device-provider operation with argument 0, consistent with a re-enumeration request. The exact virtual method name/slot has not yet been independently resolved from the IOUSBFamily class definition, so do not present the method name as proven.

There is no evidence in these two method bodies of firmware data transfer, a firmware image, or LED-control commands. The method's message-3 path is a provider call, not an observed upload sequence.

## 5. What is and is not established

**Established:**
- The companion boot kext exists separately from the main audio kext.
- It matches standard and Academic Mbox 2 USB product IDs.
- It is a small single-class `RayBootDriver` kext with `start()` and `setProperties()` methods.
- Mbox2CS sends a `MessageId = 3` registry-property message to a service identified as the Boot driver.

**Not established:**
- Whether the boot kext performs USB re-enumeration by calling a specific IOUSBDevice method, or does additional work.
- Whether it uploads firmware, changes device mode, handles recovery, or merely requests re-enumeration.
- Whether it is required for every normal startup or only a particular device state.
- The exact USB requests, if any, made by the boot kext.

Do not infer its function from the word “Boot” alone.

## 6. Next static-only analysis

Resolve the indirect IOUSBDevice provider virtual call in the message-3 path against the Mavericks IOUSBFamily class/vtable information. The IOUSBFamily x86_64 symbol table now confirms `IOUSBDevice::ReEnumerateDevice(unsigned int)` exists at 0x15f0c, but the boot-kext call's vtable slot still needs to be matched before the exact method identity is conclusive.

Do not load this kext on modern macOS, install it, or perform any device operation as part of this analysis.

## 7. IOUSBFamily symbol cross-check

The Mavericks 10.9.5 `IOUSBFamily.kext/Contents/MacOS/IOUSBFamily` x86_64 symbol table was inspected read-only. It exports:

- `IOUSBDevice::ReEnumerateDevice(unsigned int)` at 0x15f0c.
- `IOUSBDevice::_ReEnumerateDevice(...)` at 0x15fb8.
- `IOUSBDevice::ResetDevice()` at 0x15ae2.
- `IOUSBDevice::ProcessPortReEnumerate(unsigned int)` at 0x1a850.

This is a strong corroborating match for the companion boot kext's message-3 path: that path obtains the IOUSBDevice provider and calls an indirect virtual method with argument 0. Together with Mbox2CS's `MessageId = 3`, the leading interpretation is `IOUSBDevice::ReEnumerateDevice(0)`. **The exact virtual slot has not yet been mapped**, so this remains a high-confidence inference, not a completed proof. The symbol-table match does not establish any firmware upload or LED-control behaviour.

## 8. Project decision

Keep the main audio kext and companion boot kext as separate binaries and evidence tracks. The main kext remains the source for the established `initHardware` / `FirmwareHandshake` / `CreateAudioEngines` findings. The companion boot kext is now a promising, specifically matched re-enumeration investigation target, but its actual behaviour is not yet proven.

No change to the agreed architecture: user-space USB process + Core Audio HAL AudioServerPlugIn + shared-memory audio transport remains primary. DriverKit remains parked.


## 9. Exact virtual-slot identification — completed 17 December 2026

A further read-only disassembly of the Mavericks 10.9.5 x86_64 IOUSBFamily binary resolves the provider call exactly.

The relevant IOUSBFamily method is:

- `IOUSBDeviceUserClientV2::ReEnumerateDevice(unsigned int)` at 0x2d85a.

Its disassembly checks the stored device provider, loads that provider's vtable, passes the scalar argument in `%esi`, and dispatches through vtable offset `0x990`:

```asm
000000000002d88c  movq 0xd8(%rbx), %rdi
000000000002d893  movq (%rdi), %rax
000000000002d896  movl %r15d, %esi
000000000002d899  callq *0x990(%rax)
```

This is the same provider-vtable offset used by `RayBootDriver::setProperties()` in the `MessageId == 3` branch. The companion boot driver supplies scalar argument zero. Apple's own method named `IOUSBDeviceUserClientV2::ReEnumerateDevice(unsigned int)` therefore independently identifies the provider slot at `0x990` as the `IOUSBDevice::ReEnumerateDevice(unsigned int)` dispatch.

The implementation is also present at:
- `IOUSBDevice::ReEnumerateDevice(unsigned int)` at 0x15f0c.
- `IOUSBDevice::_ReEnumerateDevice(...)` at 0x15fb8.

**Conclusion (high confidence, exact virtual dispatch identified):** Mbox2CS's `MessageId = 3` is handled by `RayBootDriver::setProperties()`, which invokes `IOUSBDevice::ReEnumerateDevice(0)` on its USB-device provider.

The earlier uncertainty about the virtual slot in sections 4–7 is superseded by this direct same-offset dispatch comparison. The raw vtable byte dump was not needed; the method-to-provider dispatch in IOUSBFamily provides the decisive cross-check.

**Scope remains limited:** this proves the re-enumeration handoff only. It does not show that the companion boot kext uploads firmware, changes firmware, sends LED commands, or performs any other USB control transfer. Those remain open questions requiring separate evidence.
