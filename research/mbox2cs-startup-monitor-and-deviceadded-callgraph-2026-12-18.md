# Mbox2CS startup monitor and DeviceAdded call graph

**Research date:** 18 December 2026  
**Reference system:** OS X Mavericks 10.9.5, build 13F1911  
**Binary:** `/Library/StartupItems/Digidesign Mbox 2/Mbox2CS`  
**Binary identity:** i386 Mach-O, 38,264 bytes, SHA-256 `ca440284b5c5acba95e6365e4c97e9f6b5c85e106ae2f809fc7b93d98e59ec87`  
**Method:** Static inspection of the installed original executable using `strings`, Objective-C metadata, and saved `otool -tvV` disassembly.  
**Safety scope:** Read-only analysis. No Mbox USB requests, interface opens, resets, reconfiguration, kext operations, or hardware tests were performed.

## 1. Purpose and relationship to existing research

This note records the 18 December continuation of the Mbox2CS reverse-engineering work. It extends, rather than repeats, the earlier installer inventory and companion boot-kext analysis:

- `research/original-installer-package-inventory-and-startup-linkage-2026-12-17.md`
- `research/companion-mbox2-boot-kext-static-investigation-2026-12-16.md`
- `research/modern-macos-boot-reconstruction-gap-analysis-2026-12-16.md`

The earlier package inventory left the Objective-C selectors in `ConfigurationService::DeviceAdded:` unresolved. This investigation resolves the main branch distinction and the service class passed to the user-client connection wrapper. It does **not** yet prove every operation performed after that connection.

## 2. Monitor startup and callback

Previously captured disassembly establishes:

1. `MaudioUsbDeviceMonitor::Start` at 0x2f48 creates an IOKit matching dictionary and notification port/run-loop source.
2. It registers `_sDeviceAdded` as the matching-notification callback.
3. It invokes `_sDeviceAdded` immediately for already-present matching services, then marks the monitor started.
4. `_sDeviceAdded` iterates the services, reads a numeric registry property, and filters for vendor ID `0x0dba`.
5. For matching entries it obtains/creates the Objective-C device-entry object and forwards it to `ConfigurationService::DeviceAdded:`.

The standard and Academic Mbox 2 product IDs are subsequently distinguished in `DeviceAdded:`.

## 3. DeviceAdded: branch logic now resolved

Method: `-[ConfigurationService DeviceAdded:]` at 0x2af3.

The disassembly and Objective-C selector/string metadata establish this sequence:

1. A null device-entry argument clears the internal `_isReenumerated` guard and returns.
2. Selector reference 0x7030 invokes `GetProductId:` on the device-entry object.
3. Only product IDs `0x3000` (standard Mbox 2) and `0x4000` (Academic) are accepted.
4. Selector reference 0x702c invokes `GetDriverType:` on the configuration service.
5. The returned driver-type string is compared with the literal `Boot`.
6. **Boot branch:** if the type is `Boot`, the method uses `_isReenumerated` to avoid repeating the operation, sets the guard, invokes `ReenumerateDevice:` (selector reference 0x7028), and clears the guard again if that call reports failure.
7. **Normal/non-Boot branch:** obtains `fUserClient` (ConfigurationService field offset 0x0c), then invokes `Connect::` (selector reference 0x7024) with the service-class string `RayUserClientDevice`. If connection succeeds, it invokes two methods on `fPreferences` (field offset 0x08), passing the user-client object to the second call.

The exact preference selector mapping was already established by the 17 December Objective-C message-reference capture and is recorded in `research/original-mbox2-boot-configuration-reenumeration-2026-12-17.md`:

- `0x7020` → `LoadPreferences`
- `0x701c` → `SetPreferences:`

The 18 December draft initially missed that earlier result. No new dump is required. The call order in `DeviceAdded:` agrees with the mapping: first `LoadPreferences` with no explicit argument, then `SetPreferences:` with `fUserClient`.

**Important:** this normal branch is a connection-and-preferences path. The current evidence does not show that `DeviceAdded:` directly calls `Open`, `SendMessage:`, `SetProperty`, `GetData`, or `SetData` after connecting.

## 4. RayUsbUserClient::Connect:: mechanics

Method: `-[RayUsbUserClient Connect::]` at 0x3bd8.

The wrapper:

1. Takes a service class name as an argument.
2. Calls `IOMasterPort`.
3. Builds a matching dictionary using the supplied class name via `IOServiceMatching`.
4. Calls `IOServiceGetMatchingServices` and obtains the first matching service using `IOIteratorNext`.
5. Calls `IOServiceOpen` on that service, using task port and user-client type 0.
6. Stores the resulting connection in its instance.
7. If a non-null optional thread-function argument was supplied, starts a pthread; on thread-creation failure it closes the connection and clears the stored connection.

Because `DeviceAdded:` supplies `RayUserClientDevice`, this establishes that the normal branch attempts to open an IOKit service matching that class. It does not, by itself, establish the kernel-side class implementation, its provider, or which user-client selectors are subsequently invoked.

## 5. Boot branch and re-enumeration helper — current evidence boundary

`ConfigurationService::ReenumerateDevice:` at 0x2722:

- Obtains an object through a singleton/global object and selector reference 0x705c.
- Calls a method on that object with the device entry (selector reference 0x703c).
- If a non-null object is returned, calls a Boolean-returning method on it (selector reference 0x7038), saves that result, then calls another method on the returned object (selector reference 0x7060).
- Returns the saved Boolean result.

The new 18 December `__OBJC,__message_refs` capture resolves the two decisive calls: reference `0x703c` points to selector string address `0x5253` (`initWithDeviceEntry:`), and `0x7038` points to `0x5241` (`ReenumerateDevice`). The Objective-C metadata maps those methods to `-[RayBootDriver initWithDeviceEntry:]` at `0x411b` and `-[RayBootDriver ReenumerateDevice]` at `0x410a`. The surrounding calls at `0x705c` and `0x7060` have the object-allocation and release roles in the observed lifecycle; their selector-string addresses (`0x52a4` and `0x5482`) are retained as raw evidence rather than overclaiming a separate string-table decode.

Separately, `RayBootDriver::SendReenumerateMessage` at 0x4292 is present and its helper mechanics are established:

- Calls `CreateBaseMessage:` with integer 3.
- Calls `SendMessage:` with the resulting dictionary.
- `CreateBaseMessage:` creates a CFDictionary containing a CFNumber value 3 under the string at file offset 0x5941.
- `SendMessage:` finds/caches the boot-driver registry entry and calls `IORegistryEntrySetCFProperties`.

The companion boot kext investigation independently establishes that its `setProperties()` handler recognises `MessageId == 3` and dispatches to `IOUSBDevice::ReEnumerateDevice(0)` through the provider vtable. That handoff is documented in the companion-kext note.

**Crucial distinction:** the 18 December selector capture now closes the connecting chain. `ConfigurationService::ReenumerateDevice:` creates/initialises a `RayBootDriver` helper, invokes its `ReenumerateDevice` method, and releases the helper. The `RayBootDriver::ReenumerateDevice` implementation at `0x410a` dispatches using selector reference `0x70bc`, whose string address `0x5992` is `SendReenumerateMessage`; the method metadata maps that selector to the implementation at `0x4292`. That method constructs `MessageId = 3` and sends it to the Boot service. This proves the Boot branch reaches the message-3 helper; it does not prove firmware upload or normal-mode USB initialisation.

## 6. Other confirmed Mbox2CS user-client wrapper details

The executable contains these methods (previously disassembled):

| Wrapper | IOKit user-client selector | Call form |
|---|---:|---|
| `Open` | 0 | scalar method |
| `Close` | 1 | scalar method |
| `GetProperty` | 2 | scalar input / scalar output |
| `SetProperty` | 3 | two scalar inputs |
| `SetData` | 3 | structured input |
| `GetData` | 4 | structured output |
| `SendMessage` | 6 | one scalar input |

These wrapper implementations are known, but their call sites, exact arguments and invocation order from the device-arrival path remain unproven. Do not infer use from the fact that a wrapper exists.

## 7. Confirmed facts versus unresolved questions

### Confirmed by the captured disassembly/metadata

- Mbox2CS registers a device-arrival notification callback and also processes already-present matches.
- It filters vendor ID 0x0dba and then accepts product ID 0x3000 or 0x4000.
- It obtains the driver type and branches on the literal `Boot`.
- The Boot branch invokes `ConfigurationService::ReenumerateDevice:` with a re-entrancy guard.
- The normal branch calls `RayUsbUserClient::Connect::` with service class `RayUserClientDevice`.
- The normal branch then calls two preference methods.
- The connection wrapper matches the supplied class and opens the first matching IOKit service using user-client type 0.
- A separate `RayBootDriver::SendReenumerateMessage` helper sends message ID 3 through `IORegistryEntrySetCFProperties`.
- The companion boot-kext handler processes message ID 3 as a provider re-enumeration dispatch, documented separately.

### Not yet proven

- Preference selector mapping 0x7020 = `LoadPreferences` and 0x701c = `SetPreferences:` is already confirmed in the 17 December note; do not repeat this extraction.
- The selector-string names for the object-allocation and release references `0x705c` (target `0x52a4`) and `0x7060` (target `0x5482`) are not independently decoded in the captured excerpt; their allocation/release roles follow from the call sequence and object lifecycle.
- The Boot branch's call chain to `RayBootDriver::SendReenumerateMessage` is now established; what remains unknown is whether the re-enumeration operation causes any additional device-side behaviour beyond the provider re-enumeration dispatch.
- Which kernel class implements `RayUserClientDevice`, which provider it opens, and its supported selector semantics.
- Which user-client wrapper methods are actually called after normal-path connection, with what arguments and in what order.
- Whether any Mbox2CS path sends firmware data, configures hardware, or controls LEDs. No such action is established by this note.

## 8. Roadmap for the current Mbox2CS exploration

The following sequence is deliberately static-first. It avoids repeating USB enumeration, interface-6 discovery, Audio MIDI Setup visibility, or the already reconstructed main-kext startup sequence.

### Phase A — Finish Objective-C selector resolution

1. Reuse the 18 December `__OBJC,__message_refs` and `__TEXT,__cstring` output already captured in the conversation; do not regenerate full disassembly or metadata.
2. Decode only the still-unresolved Boot-branch references 0x705c, 0x703c, 0x7038 and 0x7060, checking both the message-reference words and the corresponding selector strings.
3. Keep the already-confirmed normal-branch mappings (0x7020 = `LoadPreferences`; 0x701c = `SetPreferences:`) closed unless contradictory raw evidence is found.
4. Record the exact receiver classes and argument relationships, and explicitly flag any mapping that cannot be established from the archived output.

**Exit criterion:** all selectors used by `DeviceAdded:` and `ConfigurationService::ReenumerateDevice:` are named and their receiver/argument relationships are documented.

### Phase B — Prove the Boot re-enumeration call chain

1. Resolve the object returned by the 0x703c call.
2. Identify its concrete Objective-C class using class metadata and the object's initializer.
3. Trace its Boolean method (0x7038) and subsequent method (0x7060).
4. Determine whether these resolve to `RayBootDriver` creation and `SendReenumerateMessage`, or to a different helper.
5. Record exact message ID, dictionary key, provider and argument only where directly supported.

**Exit criterion:** a continuous proven call chain from Boot-typed device arrival to the boot-kext message-3 handler, or a definitive finding that this is not the path.

### Phase C — Identify and trace the normal user-client implementation

1. Search the original kext binaries and their metadata for the `RayUserClientDevice` service class.
2. Identify its owning class, provider, matching personality, and any associated user-client class.
3. Map the user-client external method dispatch table to selectors 0, 1, 2, 3, 4 and 6.
4. Search Mbox2CS call sites for `Open`, `SendMessage:`, `SetProperty::`, `GetProperty::`, `SetData::` and `GetData::`.
5. Record argument values, buffers/structures, return handling, and exact call order.
6. Establish whether normal device arrival only loads preferences or also triggers hardware configuration.

**Exit criterion:** proven end-to-end normal path from `DeviceAdded:` through the service connection and all subsequent user-client operations.

### Phase D — Reconcile the three original components

Build a concise ownership and lifecycle diagram for:

- StartupItem / Mbox2CS (notification, policy, user-client calls).
- Companion `DigidesignMbox2Boot.kext` (Boot registry property and message-3 re-enumeration handling).
- Main `DigidesignMbox2.kext` (audio-driver initialization, handshake and engine creation).

Do not conflate the Boot service path with the main audio driver's `FirmwareHandshake` or engine-creation path.

**Exit criterion:** a sourced diagram and ordered startup timeline showing which component is responsible for each established operation and where uncertainty remains.

### Phase E — Translate only proven behaviour into the modern design

1. Compare the proven legacy operations against supported modern macOS user-space APIs.
2. Keep discovery/descriptor-reading and ordinary interface-6 access as already established; do not repeat them.
3. Do not replay legacy kernel service rematching in user space.
4. Do not use interface seize, force-open, killing/evicting `usbaudiod`, USB reset/re-enumeration workarounds, DriverKit/dext, SIP disabling, or paid Apple Developer membership as a route around the agreed constraints.
5. Do not send a USB request or perform a hardware test merely because a legacy call is discovered. First document its purpose, exact arguments, expected response and risk, then explicitly identify any proposed hardware operation for user review.
6. Preserve the existing project milestones: device initialisation/LED state first, real two-way Core Audio I/O second, LUNA validation last.

**Exit criterion:** a fact-based modern implementation plan with each legacy operation classified as reusable, unnecessary, unsupported, or still unknown.

## 9. Resume point

**Superseded resume point:** Phases A and B are now complete. The selector table and Boot-branch helper chain were supplied by the user and are documented in the addenda below. Resume with **Phase C**: trace the normal `RayUserClientDevice` path, wrapper call sites, and the `RayConfigurableDevice` methods using the already-saved Mavericks disassembly. Do not regenerate full disassembly or metadata.

For commands targeting Mavericks, begin a fresh terminal block with `ssh mavericks`, then run the commands only after the remote `~$` prompt appears. If already connected, omit the SSH line.

## 10. Related evidence

- [Companion boot-kext static investigation](companion-mbox2-boot-kext-static-investigation-2026-12-16.md)
- [Original installer package inventory and startup linkage](original-installer-package-inventory-and-startup-linkage-2026-12-17.md)
- [Modern macOS boot reconstruction gap analysis](modern-macos-boot-reconstruction-gap-analysis-2026-12-16.md)

No code, driver, project configuration, or hardware state was changed as part of this research.


## 9. 18 December addendum — Boot helper call chain closed

The user's targeted read-only extraction supplied the complete `__OBJC,__message_refs` table and the saved disassembly around `ConfigurationService::ReenumerateDevice:`. No new disassembly or metadata dump was generated.

### Decisive selector references

The message-reference section is a four-byte selector-pointer table. The relevant entries decode as follows:

| Message-reference address | Selector-string address | Selector / method |
|---|---:|---|
| `0x703c` | `0x5253` | `initWithDeviceEntry:` |
| `0x7038` | `0x5241` | `ReenumerateDevice` |
| `0x70bc` | `0x5992` | `SendReenumerateMessage` |

Objective-C metadata maps these selectors to:
- `-[RayBootDriver initWithDeviceEntry:]` at `0x411b`.
- `-[RayBootDriver ReenumerateDevice]` at `0x410a`.
- `-[RayBootDriver SendReenumerateMessage]` at `0x4292`.

The caller at `ConfigurationService::ReenumerateDevice:` (`0x2722`) obtains an object from the class/global receiver using reference `0x705c`, initialises it with the detected device entry using `0x703c`, invokes its Boolean `ReenumerateDevice` method using `0x7038`, then releases the object using `0x7060`. The raw selector targets for the lifecycle calls are `0x52a4` and `0x5482`; their alloc/release roles are clear from the call sequence, while their selector text was not separately printed in the captured output.

Inside `-[RayBootDriver ReenumerateDevice]`, the selector reference at `0x70bc` points to `SendReenumerateMessage`. That method calls `CreateBaseMessage:3`, creating a dictionary with `MessageId = 3`, and passes it to `SendMessage:`, which delivers it using `IORegistryEntrySetCFProperties`.

The companion `DigidesignMbox2Boot.kext` handler for `MessageId == 3` dispatches to the `IOUSBDevice::ReEnumerateDevice(0)` provider operation. The exact provider vtable slot was independently matched against Mavericks IOUSBFamily's `IOUSBDeviceUserClientV2::ReEnumerateDevice(unsigned int)` dispatch in the companion-kext note.

### Conclusion and boundary

**Established:** the Boot-typed `DeviceAdded:` branch reaches the `RayBootDriver` helper and sends message ID 3 to the companion Boot kext, which requests USB-device re-enumeration.

**Not established:** firmware upload, a firmware image, LED control, the normal-mode `RayUserClientDevice` initialisation sequence, or any safe modern-macOS equivalent. Do not replay this legacy re-enumeration operation on modern macOS; it is static historical evidence, not a proposed implementation.

**Collection scope:** read-only static inspection only. No Mbox 2 connection, USB request, interface open, reset, reconfiguration, kext operation, or hardware test was performed.


## 10. 18 December late-session metadata confirmation — user-client type encodings

A further read-only Mavericks command reprinted the existing Objective-C metadata and the complete `__OBJC,__message_refs` table. It did not include new caller disassembly, so it does not close the remaining normal-path call-site questions. It does, however, confirm the following Objective-C method type encodings:

| Method | Implementation | Objective-C type encoding |
|---|---:|---|
| `SetPreferenceData:` | `0x4bf3` | `i12@0:4^{PreferenceData=CC}8` |
| `GetPreferenceData:` | `0x4c62` | `i12@0:4^{PreferenceData=CC}8` |
| `SetData:::` | `0x4cd1` | `i20@0:4I8^v12L16` |
| `GetData::::::::` | `0x4d35` | `i40@0:4I8^v12^I16L20L24L28L32L36` |

The preference wrappers' kernel external-method selectors remain `0x3ea` (set) and `0x3e9` (get), as already documented in the 17 December preference-exchange note. The generic `SetData` and `GetData` wrappers pass caller-supplied selectors and buffers; their method signatures alone do not reveal the values or structures used by the normal device path.

The metadata also confirms that `RayConfigurableDevice` has methods `FindConfigurationDriver` (`0x497d`) and `GetFirmwareVersion:` (`0x4ae5`), in addition to its message construction/delivery methods. These are useful static-tracing targets, but their presence does not prove they are called during normal arrival or that they perform firmware transfer.

### Evidence boundary and next action

- The selector table and method metadata are confirmed; the latest command did not show any cross-reference/caller instructions.
- The normal branch is still proven only through `Connect::` followed by `LoadPreferences` and `SetPreferences:`.
- Next static task remains Phase C: trace callers of the user-client wrappers and `RayConfigurableDevice` methods, then identify the kernel-side `RayUserClientDevice` service implementation and its external-method dispatch.
- No Mbox connection, USB request, interface open, reset, or reconfiguration was involved. The Mbox is not required for this analysis.


## 11. 18 December continuation — separate user-space configuration class and next call-site pass

The user's latest read-only Mavericks output reconfirmed the Objective-C metadata and the complete `__OBJC,__message_refs` table. It did not include new instruction-level call sites.

### Important class distinction

- `RayConfigurableDevice` is an Objective-C class declared in the **Mbox2CS user-space executable**. Its metadata lists `FindConfigurationDriver` at `0x497d`, `GetFirmwareVersion:` at `0x4ae5`, `CreateBaseMessage:` at `0x48f1`, `SendMessage:` at `0x48a7`, and `initWithDeviceEntry:` at `0x4806`.
- `RayUserClientDevice` is the **IOKit service-class name string** passed by `RayUsbUserClient::Connect::` to `IOServiceMatching`. The kernel-side class/personality that publishes this service is still unidentified.
- These names must not be conflated: the presence of the user-space `RayConfigurableDevice` class does not identify the kernel implementation of `RayUserClientDevice`.

The latest metadata also confirms the type encodings:
- `SetPreferenceData:` at `0x4bf3`: `i12@0:4^{PreferenceData=CC}8`
- `GetPreferenceData:` at `0x4c62`: `i12@0:4^{PreferenceData=CC}8`
- `SetData:::` at `0x4cd1`: `i20@0:4I8^v12L16`
- `GetData::::::::` at `0x4d35`: `i40@0:4I8^v12^I16L20L24L28L32L36`

The preference-data external-method selectors remain `0x3ea` (set) and `0x3e9` (get), as already recorded. These type encodings do not reveal the caller-supplied selector values or prove that the generic data methods are used on normal device arrival.

### Phase C next pass — reuse the saved disassembly

The next useful extraction is narrowly scoped to:
1. `RayConfigurableDevice::initWithDeviceEntry:`, `FindConfigurationDriver`, and `GetFirmwareVersion:`.
2. Every instruction-level reference to Objective-C message-reference slots in the saved disassembly, so actual callers of `Open`, `GetProperty`, `SetProperty`, `SetData`, `GetData`, `SendMessage`, and the configuration-device methods can be identified.
3. The arguments, return-value tests, and call order in those callers.

The complete `Mbox2CS` disassembly and metadata files already exist on Mavericks at `/tmp/mbox2cs-disassembly.txt` and `/tmp/mbox2cs-objc-metadata.txt`. Do not regenerate them. This is static file analysis only; the Mbox is not needed and no USB operation is involved.

### External comparison lead — Linux ALSA is not the Mac call graph

The current Linux ALSA `quirks.c` contains a separate Mbox 2 boot quirk. It checks for a 646-byte configuration descriptor, polls request `0xC0/0x85` for a boot-ready response, rereads the device descriptor, resets the configuration, and then sends 48 kHz endpoint sample-rate requests to `0x85`, `0x86`, and `0x03`. This is a useful protocol comparison, but it is not evidence that Mbox2CS or the Mac driver uses the same sequence. The public Linux implementation must not be treated as permission to replay its reset or control requests on modern macOS.

A 2021 user report documents a device identified as firmware 1.24 returning boot response 1 under Linux, followed by a successful update to 1.43 and successful Linux audio enumeration. Its footnote speculates about a 1.38 threshold; that threshold is explicitly uncertain and is not adopted as a project requirement. The user's Mbox descriptor revision 1.38 and successful operation under the original Mavericks driver remain separate facts; no firmware update is proposed.

**Current conclusion:** the next evidence gap is still the normal Mbox2CS caller graph and the kernel-side implementation of `RayUserClientDevice`, not USB discovery or the already-closed Boot message-3 branch.
