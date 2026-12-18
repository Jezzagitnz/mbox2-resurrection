# Original Mbox 2 boot/configuration re-enumeration path — string and selector confirmation

Date: 2026-12-17

Source: original Mavericks installation, `/Library/StartupItems/Digidesign Mbox 2/Mbox2CS`.

This note records the additional string-table and Objective-C metadata extraction supplied on 2026-12-17. It extends the earlier disassembly notes; it does not claim that the hardware has been initialised or that firmware has been uploaded.

## Decoded strings

The `__TEXT,__cstring` dump maps the relevant virtual addresses:

| Virtual address | String |
|---|---|
| `0x5941` | `MessageId` |
| `0x50ad` | `IOService` |
| `0x50b7` | `MAudioDriverType` |
| `0x50c8` | `Boot` |
| `0x50cd` | `RayUserClientDevice` |
| `0x5b78` | `IOClass` |

## Confirmed method metadata

Objective-C metadata confirms these methods and implementation addresses:

- `-[ConfigurationService DeviceAdded:]` at `0x2af3`
- `-[ConfigurationService GetDriverType:]` at `0x2a2b`
- `-[ConfigurationService ReenumerateDevice:]` at `0x2722`
- `-[RayBootDriver FindBootDriver]` at `0x42f1`
- `-[RayBootDriver SendReenumerateMessage]` at `0x4292`
- `-[RayBootDriver CreateBaseMessage:]` at `0x4206`
- `-[RayBootDriver SendMessage:]` at `0x41bc`
- `-[RayBootDriver ReenumerateDevice]` at `0x410a`
- `-[RayConfigurableDevice FindConfigurationDriver]` at `0x497d`
- `-[RayConfigurableDevice CreateBaseMessage:]` at `0x48f1`

## Reconstructed flow

1. `ConfigurationService::DeviceAdded:` filters for standard Mbox 2 PID `0x3000` and Academic PID `0x4000`.
2. It calls `GetDriverType:`. The implementation at `0x2a2b` walks the device's `IOService` registry subtree and retrieves the `MAudioDriverType` property from an entry.
3. `DeviceAdded:` compares the returned driver-type string with `Boot`. When it matches, a guard prevents repeated handling and the method calls `ReenumerateDevice:`.
4. The boot helper constructs a base dictionary with `MessageId` as its key. `SendReenumerateMessage` calls `CreateBaseMessage:3`, so the dictionary carries numeric message ID 3.
5. `RayBootDriver::FindBootDriver` walks the `IOService` registry subtree and finds an entry whose `MAudioDriverType` property equals `Boot`.
6. `RayBootDriver::SendMessage:` sends the dictionary to that entry using `_IORegistryEntrySetCFProperties`.
7. The separately installed boot kext's `RayBootDriver::setProperties` recognises message ID 3 and calls a virtual method on its `IOUSBDevice` provider.

The final virtual call is strongly consistent with `IOUSBDevice::ReEnumerateDevice(0)`, based on the earlier disassembly and the IOUSBFamily API. Its exact vtable slot/symbol mapping remains to be independently verified. Therefore describe the final operation as a strongly supported identification, not a symbol-level proof.

## Separate configuration-driver lookup

`RayConfigurableDevice::FindConfigurationDriver` is a different registry search. It looks in the `IOService` plane for an entry whose `IOClass` property equals `RayUserClientDevice`. Do not conflate this with `RayBootDriver::FindBootDriver`, which matches `MAudioDriverType = Boot`.

## What this establishes — and what it does not

Established by the disassembly and decoded strings:

- The original software distinguishes the boot role using `MAudioDriverType = Boot`.
- The boot helper sends a property dictionary containing `MessageId = 3`.
- The dictionary is delivered to the boot driver's registry entry through `IORegistryEntrySetCFProperties`.
- The boot kext handles ID 3 by invoking a method on its USB-device provider.
- The configuration/user-client registry lookup is separate from the boot-driver lookup.

Not established:

- The exact Objective-C selector names for every call inside `ConfigurationService::ReenumerateDevice:`.
- The exact vtable slot resolution for the boot kext's USB-provider call.
- Any firmware-upload transaction in this boot-stage path.
- That the Mbox 2 has been successfully initialised on modern macOS, or that this sequence alone causes the LEDs to illuminate.

This is a reconstruction of the original boot/configuration re-enumeration path, not a claim of completed hardware initialisation.

## Normal-device preference exchange — confirmed 2026-12-17

Further disassembly and Objective-C metadata from the same `Mbox2CS` binary establish the preference path after `DeviceAdded:` has connected to the `RayUserClient` service.

The complete preference structure is:

```c
struct PreferenceData {
    unsigned char clockSource;
    unsigned char isOutputAc3;
};
```

The binary's encoded Objective-C type string is `{PreferenceData="clockSource"C"isOutputAc3"C}`. The `RayPreferences` object contains current and comparison copies of this two-byte structure, plus a read-only flag.

Confirmed user-client methods and kernel connection selectors:

| Objective-C method | Implementation | IOConnectCallMethod selector | Direction |
|---|---:|---:|---|
| `-[RayUserClient SetPreferenceData:]` | `0x4bf3` | 1002 (`0x3ea`) | Passes a two-scalar structure to the kernel user client |
| `-[RayUserClient GetPreferenceData:]` | `0x4c62` | 1001 (`0x3e9`) | Requests the two-scalar structure from the kernel user client |

Both wrappers pass a scalar count of 2 to `IOConnectCallMethod`. The Objective-C method metadata independently confirms the argument type as a pointer to `PreferenceData`.

The preference persistence methods are also now understood:

- `LoadPreferences` (`0x46f4`) creates the preference-domain string, synchronises/reads the Core Foundation preference domain, and loads the saved `Ray Clock Source` and `AC3 Output` values into the two-byte structure. If a stored value is absent, it obtains the corresponding current value through the preference object's getter before completing the structure.
- `SavePreferences` (`0x461d`) writes those two values back to the Core Foundation preference domain and calls `CFPreferencesSynchronize`.
- `SetPreferences:` (`0x451c`) passes the structure to the connected user client using the `SetPreferenceData:` selector, then updates its comparison copy.
- `GetPreferences:` (`0x456e`) obtains the structure through the user client's `GetPreferenceData:` method and updates the comparison copy when the call succeeds.

The string table independently contains `AC3 Output`, `Ray Clock Source`, `SetPreferenceData:`, and `GetPreferenceData:`; Objective-C metadata maps the latter two names to the implementation addresses above.

### Evidence boundary

This confirms a real, two-byte preference exchange between the startup service and the kernel user client. It does **not** reveal what the kernel does with the values after receiving them, whether it translates them into USB traffic, or whether this path participates in firmware loading or LED activation. Those questions require analysis of the corresponding `RayUserClient` implementation in the original kernel extension(s).

The method names and selector numbers are confirmed. The precise mapping of the two anonymous selector-reference addresses used inside `RayPreferences` is not needed to establish the exchange because the calls' argument shape, method metadata, and wrapper implementations agree.



## Message construction and delivery — confirmed 2026-12-17, 15:29 NZDT

A further `otool -tvV` extraction of `Mbox2CS` confirms the actual property-message construction and delivery:

- `-[RayBootDriver CreateBaseMessage:]` (`0x4206`) creates a mutable Core Foundation dictionary.
- It creates a `CFNumber` from the method's numeric argument and inserts it under the key at string address `0x5941`, already decoded as `MessageId`.
- `-[RayBootDriver SendReenumerateMessage]` (`0x4292`) passes the literal value `3` to `CreateBaseMessage:`.
- `-[RayBootDriver SendMessage:]` (`0x41bc`) lazily obtains and caches the target registry entry if its entry field is null, then calls `IORegistryEntrySetCFProperties` with the message dictionary. It returns true when that I/O Registry call returns `KERN_SUCCESS` (zero).
- `-[RayBootDriver FindBootDriver]` (`0x42f1`) iterates the `IOService` plane and compares the `MAudioDriverType` property against `Boot`; it releases the iterator and temporary Core Foundation objects on exit.

This makes the user-space side of the exchange concrete: it is a dictionary containing `{ MessageId = 3 }` delivered as I/O Registry properties to the boot-driver entry. The success result confirms that the property-setting operation succeeded; it does not by itself prove that the USB device completed re-enumeration.

The next unresolved point is the post-re-enumeration path: how `Mbox2CS` responds when the device returns with its non-boot driver type, and which kernel extension then owns the normal device path. No firmware transfer has been identified in this exchange.


## Normal-device arrival branch — selector mapping confirmed 2026-12-17, 15:34 NZDT

A targeted disassembly of the complete `-[ConfigurationService DeviceAdded:]` method (IMP `0x2af3`) and `otool -v -s __OBJC __message_refs` output now resolve the previously anonymous message-reference addresses:

| Message-reference address | Selector |
|---|---|
| `0x7024` | `Connect::` |
| `0x7020` | `LoadPreferences` |
| `0x701c` | `SetPreferences:` |
| `0x7028` | `ReenumerateDevice:` |
| `0x702c` | `GetDriverType:` |
| `0x7030` | `GetProductId:` |

The normal-device branch in `DeviceAdded:` calls `Connect::` on its user-client wrapper, passing the string at `0x50cd`, decoded as `RayUserClientDevice`, and the callback stored at global `0x601c`. If the call returns zero, the method calls `LoadPreferences` on the preferences object, followed by `SetPreferences:` with the connected user-client object. The nonzero return path skips those preference calls. Temporary Core Foundation objects are then released.

This confirms the normal-device hand-off at the helper level: connect to the service identified by `RayUserClientDevice`, load persisted preferences, and apply them to the connected user client. The string is the service name supplied to `Connect::`; it should not be casually described as the Objective-C class name. The separate string `RayUserClient` also exists in the binary and needs to be interpreted in its own call-site context.

### Evidence boundary

The selector names and branch call order are directly confirmed by Objective-C message-reference metadata and the `DeviceAdded:` disassembly. The successful connection is inferred from the zero-return branch. This does not show what the kernel user client does with the preference values, establish any USB control transfer, or identify a firmware upload or LED activation command.
