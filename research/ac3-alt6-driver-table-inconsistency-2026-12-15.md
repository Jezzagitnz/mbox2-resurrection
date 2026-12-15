# Legacy AC3 alt-6 path is not resolvable in this driver build — 15 December 2026

## Executive finding

The original driver's AC3 preference path is internally inconsistent in the exact archived Mavericks binary (SHA-256 `7dd2fb0d19b80aa3615aa72866c00a98345fbc6e3e375e70d9cbca6411539f9d`).

- `RayPrefData::GetAlternateSetting()` returns alternate 6 when the AC3 preference byte is nonzero.
- `RayPrefData::IsInterfaceEnabled()` then enables only interface 3.
- The USB configuration descriptor does contain interface 3 alternate 6, with endpoint `0x04` OUT isochronous, 192-byte max packet, and no IN endpoint.
- However, the driver's `kAltInfoCount` is 12 and `kAltInfo` contains only interfaces 2–5 at alternate settings 0, 2 and 3. There is no interface-3/alt-6 record.
- `GetAlternateSettingInfo(interface, alternate, out)` iterates exactly `kAltInfoCount` records in 28-byte steps and returns false when no interface/alternate pair matches.
- `MaudioShDrRayUsbInterfaceService::SetAlternateSetting(6)` treats that false result as an error (`kIOReturnError` path); its special handling applies only to marker values `0xff` and `0xfe`, not alt 6.
- `CommonConfigureSteps()` propagates the alternate-setting error. Therefore the normal engine-initialisation path cannot successfully apply AC3 alt 6 in this binary unless there is a separate, unobserved bypass.

This is not a problem for the standard Mbox 2 default path: Internal clock / AC3 off selects alt 3 and uses interfaces 2, 4 and 5.

## Exact control-flow evidence

### Alternate selection

`RayPrefData::GetAlternateSetting()` returns:
- 6 when `IsOutputAc3()` is true;
- otherwise 2 for S/PDIF clock source value 1;
- otherwise 3 for Internal clock source value 0.

### Table lookup

`MaudioShDrRayUsbEngine::GetAlternateSettingInfo()` at `0x7dc4`:
1. Reads the one-byte `kAltInfoCount`.
2. Starts at `kAltInfo`.
3. Compares each record's interface number byte at offset 0 and alternate byte at offset 1.
4. Advances by `0x1c` (28 bytes) for each record.
5. Returns true and copies the record only when both values match.
6. Returns false when no record matches.

The table count is 12. Its records cover four stream interfaces (2, 3, 4, 5) at three alternate settings (0, 2, 3). No alt-6 record exists.

### Service failure

`MaudioShDrRayUsbInterfaceService::SetAlternateSetting()` at `0x445e` calls `GetAlternateSettingInfo()` at vtable slot `+0xd08`. If the returned Boolean is false, it jumps to the error return without calling the interface wrapper's `SetAlternateSetting()`.

Only the special markers `0xff` and `0xfe` take separate branches that map to alt 2 and alt 1. The AC3-selected value 6 does not use either branch.

### Error propagation

`CommonConfigureSteps()` obtains the selected alternate, sets all stream interfaces to alt 0, and then calls engine `SetAlternateSetting(selected)`. It checks the return code and exits the configuration path on failure. The normal `RayEngine::initHardware()` path then fails rather than registering a configured engine.

## Descriptor versus driver-table distinction

The descriptor's existence of interface 3 alt 6 does not make it usable by the original driver's service code. The driver needs a matching `kAltInfo` record to select the interface wrapper type/endian profile and construct the interface-specific object. That metadata is absent.

Do not “fix” this by inventing a 13th table record or synthesising type/endian values from the descriptor. The actual interface class, endpoint format, sample-rate semantics, and AC3 data packing need independent evidence before any implementation.

## Implementation consequence

The pure C++ boot model now exposes `hasAlternateSettingInDriverTable(interface, alternate)`. It returns false for interface 3 alt 6, and tests this condition. The AC3 selection helper continues to report alt 6 as unresolved rather than supported.

The standard Mbox 2 default remains:
- Internal clock, AC3 off;
- alt 3 on interfaces 2, 4 and 5;
- interface 3 remains alt 0;
- playback endpoint 0x03, feedback 0x83, capture endpoints 0x85 and 0x86.

## Safety

Static-only analysis. No USB request, alternate-setting change, reset, re-enumeration, interface seizure, `usbaudiod` change, or hardware test was performed or authorised.
