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

**Evidence boundary:** absence of obvious named USB-transfer imports/strings is not proof that no transfer can occur indirectly or through a provider/vtable call. The decisive code is in the two method bodies, which still require focused disassembly.

## 3. Relationship to Mbox2CS

Separately, Mbox2CS's `RayBootDriver` helper:
- finds the boot service in IORegistry using the `MAudioDriverType = Boot` property;
- constructs a property dictionary containing `MessageId`;
- sends that dictionary using `_IORegistryEntrySetCFProperties`;
- its `SendReenumerateMessage` method uses message ID 3.

This is evidence for a property-message-driven re-enumeration request. It is not evidence of firmware upload. The companion kext's `setProperties()` is the natural place to trace how that message is handled.

## 4. What is and is not established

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

## 5. Next static-only analysis

Disassemble the x86_64 implementations at 0x0c10 (`start`) and 0x0c80 (`setProperties`). Resolve every call target, especially any indirect virtual call through the IOUSBDevice provider. Then compare the handler's message key/value handling with Mbox2CS's `MessageId = 3` dictionary.

Do not load this kext on modern macOS, install it, or perform any device operation as part of this analysis.

## 6. Project decision

Keep the main audio kext and companion boot kext as separate binaries and evidence tracks. The main kext remains the source for the established `initHardware` / `FirmwareHandshake` / `CreateAudioEngines` findings. The companion boot kext is now a promising, specifically matched re-enumeration investigation target, but its actual behaviour is not yet proven.

No change to the agreed architecture: user-space USB process + Core Audio HAL AudioServerPlugIn + shared-memory audio transport remains primary. DriverKit remains parked.
