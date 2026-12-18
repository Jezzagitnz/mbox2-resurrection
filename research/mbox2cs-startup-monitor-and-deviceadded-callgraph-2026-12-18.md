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

The selector references 0x703c, 0x7038, 0x7060 and the singleton selector reference 0x705c have **not yet been resolved to names** in this exploration. Therefore this method is not yet proven to instantiate `RayBootDriver` or call `SendReenumerateMessage`.

Separately, `RayBootDriver::SendReenumerateMessage` at 0x4292 is present and its helper mechanics are established:

- Calls `CreateBaseMessage:` with integer 3.
- Calls `SendMessage:` with the resulting dictionary.
- `CreateBaseMessage:` creates a CFDictionary containing a CFNumber value 3 under the string at file offset 0x5941.
- `SendMessage:` finds/caches the boot-driver registry entry and calls `IORegistryEntrySetCFProperties`.

The companion boot kext investigation independently establishes that its `setProperties()` handler recognises `MessageId == 3` and dispatches to `IOUSBDevice::ReEnumerateDevice(0)` through the provider vtable. That handoff is documented in the companion-kext note.

**Crucial distinction:** existence and implementation of `RayBootDriver::SendReenumerateMessage` do not prove that `ConfigurationService::ReenumerateDevice:` reaches it. The connecting selector chain remains the immediate question.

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
- Exact selector-name mapping for 0x705c, 0x703c, 0x7038 and 0x7060 in `ConfigurationService::ReenumerateDevice:`.
- Whether the Boot branch actually reaches `RayBootDriver::SendReenumerateMessage`.
- Whether `RayBootDriver` is created by the unresolved object factory call, and what its lifecycle is.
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

Resume with **Phase A, step 1**: obtain the Objective-C message-reference table from the Mavericks-hosted binary. The earlier attempt accidentally ran on the MacBook Pro and therefore found neither the Mavericks binary nor its `/tmp/mbox2cs-disassembly.txt`; no source or hardware state was changed. The disassembly and metadata files already exist on Mavericks and should be reused, not regenerated.

For commands targeting Mavericks, begin a fresh terminal block with `ssh mavericks`, then run the commands only after the remote `~$` prompt appears. If already connected, omit the SSH line.

## 10. Related evidence

- [Companion boot-kext static investigation](companion-mbox2-boot-kext-static-investigation-2026-12-16.md)
- [Original installer package inventory and startup linkage](original-installer-package-inventory-and-startup-linkage-2026-12-17.md)
- [Modern macOS boot reconstruction gap analysis](modern-macos-boot-reconstruction-gap-analysis-2026-12-16.md)

No code, driver, project configuration, or hardware state was changed as part of this research.
