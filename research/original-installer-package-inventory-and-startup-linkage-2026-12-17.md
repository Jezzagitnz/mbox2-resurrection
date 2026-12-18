# Original Mbox 2 installer — package inventory and startup-research linkage

**Research date:** 17 December 2026  
**Repository branch:** `mbox2-matt-integration`  
**Scope:** Read-only installer inspection and static reverse-engineering cross-reference. The installer was expanded for inspection; no package scripts were run and no driver was installed.

## 1. Source archive

The original installer disk image is preserved in the repository:

- Path: `research/original-installers/Mbox2USBFamily_10_3_9_Mac_83297.dmg`
- SHA-256: `6eb31d5cf6c591e7613fe898a49431d38a9d0859944ad5454c320ff384fe7970`
- Git blob size: 2,237,901 bytes
- Installer package inside the image: `Mbox 2 Driver 10.3.9.pkg`
- Package identifier: `com.avid.installer.osx.Mbox2USBDriver`
- Package version: `10.3.9`
- PackageInfo reported 92 installed files and 2,776 install kB.

The DMG is the immutable source archive for this inventory. The SHA-256 above is the local file hash recorded when it was archived; the Git blob size is a separate repository fact.

## 2. Expanded package inventory

The package was expanded locally without running Installer. The package payload is a gzip archive; the recorded uncompressed Payload size is 2,727,424 bytes. The package BOM identifies the following relevant components:

| Installer path / component | Recorded size or version | Role in this research |
|---|---:|---|
| `System/Library/Extensions/DigidesignMbox2.kext` | 434,424-byte executable; 10.3.9f4 | Main Mbox 2 audio driver; extensively analysed on Mavericks |
| `System/Library/Extensions/DigidesignMbox2Boot.kext` | 62,160-byte executable; 10.3.5f211 | Separate companion boot kext; purpose and relationship require independent analysis |
| `Library/StartupItems/Digidesign Mbox 2/Mbox2CS` | 38,264-byte executable; i386 | StartupItem configuration/device-monitor helper; current focus of the callback and user-client analysis |
| `Library/StartupItems/Digidesign Mbox 2/Digidesign Mbox 2` | script | StartupItem entry script; its exact actions still need to be cross-referenced against the package and runtime configuration |
| `Library/StartupItems/Digidesign Mbox 2/CheckKextForOs` | script/helper | OS compatibility/startup support; exact behaviour not yet audited |
| `Library/StartupItems/Digidesign Mbox 2/getCurrentUser` | helper | Startup support; exact behaviour not yet audited |
| `Library/StartupItems/Digidesign Mbox 2/isJaguar` | helper | OS-version support; exact behaviour not yet audited |

Other package entries include MIDI plug-ins and a preference pane. This is a package-level inventory, not a complete per-file manifest.

**Important archival boundary:** the DMG is in GitHub. The expanded package directory and extracted proprietary payload files were inspected locally but have not been committed as repository files. This document records interpreted metadata only; it does not publish the proprietary kexts, Mbox2CS executable, raw disassembly, or the package payload.

## 3. Binary identity cross-reference

The independently recorded Mavericks reference installation provides these exact identities:

| Binary | Version | Size | SHA-256 |
|---|---:|---:|---|
| `DigidesignMbox2` | 10.3.9f4 / 10.3.9.12 | 434,424 | `7dd2fb0d19b80aa3615aa72866c00a98345fbc6e3e375e70d9cbca6411539f9d` |
| `DigidesignMbox2Boot` | 10.3.5f211 | 62,160 | `ac9d81dd9fb403fe9598f1acff9c7b55d19660a1a077aed33e10035daaf908a2` |
| `Mbox2CS` | package inventory: i386 | 38,264 | Not yet recorded |

The two kext hashes and versions are recorded in the existing companion-kext investigation. The package BOM sizes agree with the recorded executable sizes for both kexts. A hash for the package's Mbox2CS executable has not yet been captured; do not infer one from its size or architecture.

## 4. How Mbox2CS fits the known startup path

The package shows that the legacy installation did not consist solely of a kernel extension. It also installed a StartupItem and a separate 32-bit helper, Mbox2CS. The helper's presence is now directly confirmed by the original package inventory.

Existing reverse engineering identifies these Mbox2CS classes and methods:

- `ConfigurationService::DeviceAdded:`
- `MaudioShDrRayUsbDeviceEntry`
- `MaudioUsbDeviceMonitor::Start:`
- C callback `_sDeviceAdded`
- `RayUsbUserClient`

### Device notification and model filtering

The newly captured disassembly establishes this sequence at a structural level:

1. `MaudioUsbDeviceMonitor::Start:` sets up an IOKit matching/notification path and registers `_sDeviceAdded` as a callback.
2. `_sDeviceAdded` iterates matching IORegistry objects, reads a numeric property, and accepts vendor ID `0x0dba`.
3. For accepted vendor entries, the callback creates/obtains the corresponding Objective-C device-entry object and forwards it to `ConfigurationService::DeviceAdded:`.
4. `DeviceAdded:` reads the product ID and accepts `0x3000` (standard Mbox 2) or `0x4000` (Academic variant).
5. It then obtains a further object and compares a CFString property against a string constructed from a constant. One branch uses the global `isReenumerated` guard and invokes another Objective-C method; the other branch makes additional Objective-C calls using registry-entry fields.

The selector names represented by the Objective-C metadata references in this method have not yet been resolved. Therefore the last two steps must not yet be described as a proven kernel-client open, firmware load, or device initialisation action.

### User-client transport wrapper

The Mbox2CS `RayUsbUserClient` methods provide an IPC wrapper around an IOKit user-client connection. The inspected methods establish:

| Wrapper method | User-client selector | Call form |
|---|---:|---|
| `Open` | 0 | scalar method, no inputs |
| `Close` | 1 | scalar method, no inputs |
| `GetProperty` | 2 | scalar input and scalar output |
| `SetProperty` | 3 | two scalar inputs |
| `SetData` | 3 | structured input, 40-byte structure |
| `GetData` | 4 | structured output, 40-byte buffer |
| `SendMessage` | 6 | one scalar input |

The shared selector number 3 is not a contradiction: `SetProperty` uses `IOConnectCallScalarMethod`, while `SetData` uses `IOConnectCallMethod` with structured input. Selector numbers alone do not identify the kernel-side operation names or the meanings of their arguments.

The wrapper methods are confirmed. Their actual call sites, argument values, and order in the device-arrival path remain to be mapped.

## 5. Relationship to the main kext's established initialisation

The main Mavericks driver has a separate, already documented `initHardware()` path:

1. Set USB configuration 1.
2. Locate the AudioControl interface and read the device revision.
3. Synchronously rematch interface 0.
4. Synchronously rematch interface 6, subject to the interface-0 success gate.
5. Call the one-byte `FirmwareHandshake(false)` polling routine.
6. Create the Ray audio engines only when both interface rematches succeed.

The engine then creates interface-service objects for streaming interfaces 2, 3, 4 and 5 and performs its own hardware configuration. This main-driver sequence must not be conflated with Mbox2CS's IOKit notification callback.

The current evidence supports a layered legacy architecture:

- **StartupItem / Mbox2CS:** user-space startup and device-notification/configuration helper.
- **DigidesignMbox2Boot.kext:** separate companion kernel extension, still under investigation.
- **DigidesignMbox2.kext:** main audio-driver implementation and engine lifecycle.

The exact responsibility boundary between Mbox2CS, the companion boot kext, and the main audio kext is not yet proven. In particular, the name `Mbox2Boot` is not evidence by itself that the companion kext uploads firmware or is required on every normal boot.

## 6. Next static-analysis work, in priority order

1. **Resolve the Mbox2CS Objective-C metadata.** Map the selector references used by `DeviceAdded:` and `_sDeviceAdded` to their actual selector strings and class methods.
2. **Trace the real call sites of `RayUsbUserClient`.** Establish whether `Open`, `GetProperty`, `SetProperty`, `SetData`, `GetData`, or `SendMessage` are called from device arrival, re-enumeration, or another startup routine. Record exact argument values and call order.
3. **Audit the StartupItem script.** Determine what process it launches, how it handles startup/shutdown, and whether it loads or communicates with either kext.
4. **Inspect the companion `DigidesignMbox2Boot.kext`.** Record its personality, dependencies, symbols, strings and USB API call sites. Do not infer its function from its name.
5. **Correlate the three components.** Build a call/ownership/lifecycle diagram showing which component detects the device, opens the user client, sends any boot/configuration messages, and hands off to the main audio driver.
6. **Capture the Mbox2CS SHA-256** from the extracted package executable and record architecture/version metadata.

All of this can be done statically from the archived installer and existing reference binaries. Do not execute the old StartupItem, load either kext, run the installer, or send new USB requests as part of this analysis.

## 7. Evidence and related research

- `research/original-installers/Mbox2USBFamily_10_3_9_Mac_83297.dmg` — original installer archive.
- `research/companion-mbox2-boot-kext-static-investigation-2026-12-16.md` — companion boot-kext identity and open questions.
- `research/original-driver-offline-analysis-plan-2026-12-15.md` — main kext identity and remaining static-analysis tasks.
- `research/original-driver-static-collection-packet-2026-12-15.md` — private/static collection targets and evidence rules.
- `research/reconstructed-standard-mbox2-boot-sequence-2026-12-15.md` — main kext's reconstructed startup and engine sequence.
- `research/milestone-1-usb-startup-2026-12-07.md` — main kext startup path and modern-macOS observations.

## 8. Confidence summary

| Finding | Status |
|---|---|
| Original 10.3.9 DMG is archived in GitHub | Confirmed |
| Package identifier/version and relevant component inventory | Confirmed from package metadata/BOM inspection |
| Main and companion kext identities | Confirmed by prior Mavericks binary inventory |
| Mbox2CS architecture and size | Confirmed by package inventory |
| Mbox2CS monitors Digidesign vendor ID and filters the two product IDs | Confirmed by inspected disassembly |
| Mbox2CS has a user-client wrapper with selectors 0, 1, 2, 3, 4 and 6 | Confirmed by inspected wrapper implementations |
| Which user-client methods are called during device startup | Unresolved |
| Exact Objective-C selector names and downstream method behaviour in `DeviceAdded:` | Unresolved |
| Exact role of `DigidesignMbox2Boot.kext` | Unresolved |
| Whether Mbox2CS performs firmware upload or boot-state changes | Unresolved |

This record is an evidence index and research map, not a claim that the legacy boot process has been fully reconstructed.

## 9. Additional Mbox2CS binary identity and class surface

A subsequent read-only inspection of the extracted StartupItem executable on the Mavericks reference system supplied the following binary identity, which was not available when the initial package inventory was written:

- Architecture: Mach-O i386.
- Size: 38,264 bytes (agrees with the package inventory).
- SHA-256: `ca440284b5c5acba95e6365e4c97e9f6b5c85e106ae2f809fc7b93d98e59ec87`.
- Linked libraries/frameworks: Foundation, IOKit, CoreFoundation, CoreServices and libobjc.
- Objective-C classes identified in the binary: `ConfigurationService`, `MaudioUsbDeviceMonitor`, `RayUsbUserClient`, `RayUserClient`, `RayBootDriver` and `RayPreferences`.
- `RayUserClient` is a subclass of `RayUsbUserClient`.

The `RayUsbUserClient::Connect` implementation finds the supplied IOKit class/service, calls `IOServiceOpen` with connection type 0, stores the resulting connection, and has an optional pthread-start path. This confirms that the helper contains a real IOKit user-client connection layer; it does not yet establish which user-client class is opened by the normal Mbox 2 device-arrival path or which selectors are invoked there.

The `RayBootDriver` symbol surface includes `CreateBaseMessage`, `SendReenumerateMessage` and `FindBootDriver`. The inspected disassembly contains a registry-property-based re-enumeration path. This is a distinct lead worth tracing, but its presence does not prove that the normal standard-Mbox-2 startup callback invokes it, nor that it uploads firmware.

## 10. Updated next-analysis order and evidence boundary

The next useful static task is now to resolve the Objective-C selector references and the concrete IOKit class name supplied to `RayUsbUserClient::Connect`, then trace callers from `ConfigurationService::DeviceAdded:`. In parallel, trace the `RayBootDriver` message-building and re-enumeration methods independently. Only a proven call edge can connect that path to ordinary device arrival.

The repository currently archives the original DMG and the interpreted inventory in this document. It does **not** contain the expanded proprietary package payload, the Mbox2CS executable, or its raw disassembly. The hash and structural findings above are recorded from the local read-only inspection; they do not make the extracted executable or full instruction listing available for further inspection from GitHub alone. No package script was run and no binary or kext was executed.



## 11. StartupItem launch path — additional script evidence

A subsequent read-only inspection of the original Mavericks StartupItem scripts establishes two concrete actions that were not recorded in the initial package inventory:

- The StartupItem launches the helper as `"Mbox2CS" start &`. The process is presented as **“Digidesign Mbox 2 Configuration Service.”**
- The associated `DigidesignLoader` path loads three separately named kernel extensions: `DigiMem.kext`, `DigiIO.kext`, and `DigiDal.kext`.

This is stronger than merely knowing that the package contains a StartupItem: it confirms that the legacy installation starts Mbox2CS as a background configuration service and has a loader path for the three named kexts.

### What this does not establish

- The command alone does not reveal the order or conditions under which the loader and helper are invoked; that requires the complete StartupItem script and its called helpers to be traced.
- The three `Digi*.kext` names must not be conflated with the separately inventoried `DigidesignMbox2.kext` and `DigidesignMbox2Boot.kext`. The relationship between the generic DigiMem/DigiIO/DigiDal components and the Mbox-specific bundles remains to be established from bundle identifiers, dependencies, personalities and loader call sites.
- Launching Mbox2CS does not prove that its normal device-arrival callback sends a boot/re-enumeration message. The `RayBootDriver` methods remain a separate lead until a caller edge connects them to the ordinary standard-Mbox-2 arrival path.
- No firmware upload, USB boot command, or LED-control operation is established by the StartupItem launch line.

### Updated linkage model

The currently evidenced legacy installation structure is therefore:

1. **StartupItem:** starts the “Digidesign Mbox 2 Configuration Service” process using `Mbox2CS start &`; the loader path also loads `DigiMem.kext`, `DigiIO.kext`, and `DigiDal.kext`.
2. **Mbox2CS:** monitors IOKit device notifications, filters Digidesign vendor/product identifiers, and contains IOKit user-client and boot-helper classes.
3. **Mbox-specific kernel bundles:** the package separately contains `DigidesignMbox2.kext` (10.3.9f4) and `DigidesignMbox2Boot.kext` (10.3.5f211). Their exact runtime dependency and division of responsibility remain unresolved.
4. **Main Mbox audio driver:** its `initHardware()` path and subsequent audio-engine lifecycle are independently reconstructed in the existing Mavericks research.

This is a component/lifecycle map, not yet a proven end-to-end call graph. In particular, the script's loader path and Mbox2CS device-arrival path have not yet been joined to a specific boot-kext method or USB transaction.

### Next discriminating static checks

1. Extract the complete StartupItem script and `DigidesignLoader` helper logic into a private local analysis record; identify exact invocation order, arguments, conditions and exit handling.
2. Compare the bundle identifiers, IOKit personalities and dependency declarations of `DigiMem.kext`, `DigiIO.kext`, `DigiDal.kext`, `DigidesignMbox2.kext`, and `DigidesignMbox2Boot.kext`.
3. Resolve the Objective-C selector references in `ConfigurationService::DeviceAdded:` and the concrete class string passed to `RayUsbUserClient::Connect`.
4. Trace actual callers of `RayUsbUserClient::SendMessage`, `SetProperty`, `GetProperty`, `SetData`, and `GetData`; the wrapper implementations and method indices are known, but selector numbers and buffer sizes alone do not prove which calls occur during normal device arrival.
5. Trace `RayBootDriver::CreateBaseMessage`, `SendReenumerateMessage`, and `FindBootDriver` independently, then look for a concrete caller edge from the standard Mbox 2 arrival path.

All checks remain static and read-only. Do not run the old StartupItem, load any legacy kext, install the package, or send USB requests.


## 12. Mbox2CS address index — targeted call-graph follow-up

The earlier Mavericks terminal inspection recorded the following symbol/function entry addresses for the 38,264-byte i386 Mbox2CS executable (SHA-256 `ca440284b5c5acba95e6365e4c97e9f6b5c85e106ae2f809fc7b93d98e59ec87`):

| Function / method | Recorded address | Why it matters |
|---|---:|---|
| `ConfigurationService::DeviceAdded:` | `0x2af3` | Main product-filtering and device-arrival decision point |
| `MaudioUsbDeviceMonitor::initWithObserver:` | `0x2d8a` | Notification monitor construction |
| `_sDeviceAdded` | `0x2e56` | IOKit matching callback |
| `RayUsbUserClient::Connect` | `0x3bd8` | Resolves a matching service and opens an IOKit user-client connection |
| `RayUsbUserClient::SendMessage:` | `0x3d69` | Wrapper for scalar user-client method 6 |
| `RayUsbUserClient::SetProperty:` | `0x3dbf` | Wrapper for scalar user-client method 3 |
| `RayUsbUserClient::GetProperty:` | `0x3e15` | Wrapper for scalar user-client method 2 |
| `RayUsbUserClient::Open` | `0x3ed1` | Wrapper for scalar user-client method 0 |
| `RayUsbUserClient::GetData:` | `0x3f93` | Wrapper for structured-output user-client method 4 |

The address for `RayBootDriver::SendMessage:` was only partially captured in the available terminal excerpt and is deliberately omitted rather than reconstructed from a truncated value.

### What this adds to the call-graph plan

The useful inspection windows are now concrete:

1. Start at `0x2af3` and follow every direct and Objective-C-dispatched call made by `DeviceAdded:`. Resolve the selector references in its metadata and record the exact arguments passed to each callee.
2. At `0x3bd8`, identify the constant/class string passed into `IOServiceMatching` and follow the returned service to `IOServiceOpen`. This determines which IOKit user-client class the wrapper can connect to; it does not alone prove that `DeviceAdded:` uses it.
3. At each wrapper address, identify cross-references/callers and capture the actual scalar values, structure bytes, and call order. The method numbers in the wrapper table are not sufficient to infer the kernel-side operation.
4. Follow the `RayBootDriver` methods separately, then search for a concrete caller edge from the standard-Mbox-2 `DeviceAdded:` branch. Do not join the boot-helper and normal device-arrival paths merely because they reside in the same executable.

### Evidence limits

These addresses are an index to the previously inspected executable, not an archived disassembly. The executable and raw instruction listing are not in the public repository, so the call graph cannot be independently reconstructed from GitHub at this point. The exact Mbox2CS hash ties the address index to a binary identity, but does not substitute for the missing instruction bytes.

No new USB behaviour, runtime sequence, firmware upload, or boot-kext dependency is inferred here. This addendum records only the address-level evidence and the next static cross-reference steps.


## 13. 18 December correction — Mbox2CS structured wrapper sizes and class boundary

The earlier 40-byte descriptions in Section 4 were incorrect. Reinspection of the saved Mbox2CS wrapper disassembly establishes a 28-byte structured input for `SetData` and a 28-byte structured output buffer for `GetData`. The method type encodings alone are not buffer-size evidence; the correction is based on the wrapper's IOKit call arguments in the saved disassembly.

The latest Objective-C metadata also identifies `RayConfigurableDevice` as a class in the Mbox2CS executable, with `FindConfigurationDriver` at `0x497d` and `GetFirmwareVersion:` at `0x4ae5`. This is a user-space class and must not be mistaken for the kernel IOKit service named by the string `RayUserClientDevice`, which is passed to `IOServiceMatching` by `RayUsbUserClient::Connect::`. The kernel-side owner/personality for `RayUserClientDevice` remains unresolved.

The next static pass is therefore to map the callers of these methods and identify the actual kernel-side service implementation. No USB or hardware operation is required.
