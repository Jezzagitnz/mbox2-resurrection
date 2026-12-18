# Standard Mbox 2 default interface selection and boot alternate — 15 December 2026

## Executive finding

The original Mavericks driver’s default boot configuration for the standard Mbox 2 is now much more specific:

- default clock source preference is **Internal** (value 0);
- AC3 output preference defaults off (value 0);
- the standard Mbox 2 device type is type 0;
- default enabled stream interfaces are 2, 4 and 5; interface 3 is disabled;
- this produces the original driver's 2-channel output / 4-channel input stream format;
- the original driver's default alternate-setting selector therefore returns **alternate setting 3**, not 2.

If the clock source is changed to S/PDIF (value 1), the selector returns alternate setting 2. This explains a significant discrepancy with the Linux quirk, which hard-codes alternate setting 2 for playback and capture. The Linux alt-2 configuration must not be assumed to be the original driver's default internal-clock configuration.

## Exact binary identity

The evidence comes from private static reports of the exact archived Mavericks x86_64 kext, SHA-256:

`7dd2fb0d19b80aa3615aa72866c00a98345fbc6e3e375e70d9cbca6411539f9d`.

No executable was run or loaded and no USB hardware was accessed. The original binary and full disassembly remain private.

## 1. Default preference bytes

`RayDevice::CreateAudioEngines()` at `0xc9ca`:

1. Allocates a `RayEngine`.
2. Calls its `init(dictionary, PreferenceData*)` method.
3. Passes the device's dictionary at `this + 0x128`.
4. Passes the device's `PreferenceData` structure at `this + 0x158`.
5. Registers the engine only if initialisation succeeds.

`RayEngine::init()` at `0xb5e4` calls `RayPrefData::init(PreferenceData*)` at `0xb2b2`. That method writes a zero 16-bit word to the start of the supplied preference structure before retaining its pointer. Thus, on this startup path, the first two preference bytes are initialised to zero before `initHardware()` uses them.

The accessors establish the field meanings:

- `RayPrefData::GetClockSource()` reads byte 0.
- `RayPrefData::IsOutputAc3()` reads byte 1 and returns true when it is nonzero.

The clock-source selector created by `RayEngine::CreateControls()` maps:
- value 0 → `Internal`;
- value 1 → `S/PDIF`.

The user-client preference path can later replace these bytes: `UcSetPreferenceDataPerform()` copies the two-byte preference structure and calls `RayEngine::SetPreferenceData()` for existing engines. `SetPreferenceData()` updates the engine's preference pointer and synchronises the selector control's current value. That is a later user preference change, not the initial default.

## 2. Exact alternate-selection rule

The `RayPrefData` vtable symbol is at `0x26430`; its Itanium address point is `0x26440`. Slot `+0x48` contains the pointer to `RayPrefData::IsOutputAc3()` at `0xb370).

`RayEngine::GetAlternateSetting()` at `0xc2d0` therefore implements:

| Preference state | Returned alternate |
|---|---:|
| AC3 output enabled (byte 1 nonzero) | 6 |
| AC3 off, clock source value 1 (S/PDIF) | 2 |
| AC3 off, clock source value 0 (Internal) | 3 |

The function does not choose alternate setting from the sample-rate argument; it branches on the AC3 and clock-source preferences.

Because `RayPrefData::init()` clears the first two preference bytes, the default standard Mbox 2 path is Internal / AC3 off and returns alternate 3.

## 3. Enabled interface set and channel topology

The four `kStreamInterface` records at `0x1dab0` are 12 bytes each:

| Interface | Direction field | Type field |
|---:|---:|---:|
| 2 | 0 (output) | 0 |
| 3 | 0 (output) | 1 |
| 4 | 1 (input) | 3 |
| 5 | 1 (input) | 2 |

`RayPrefData::IsInterfaceEnabled(interfaceNumber)` implements:

- If AC3 output is enabled, only interface 3 is enabled.
- Otherwise, the bit mask `0x34` is tested. This enables interface numbers 2, 4 and 5, and disables interface 3.

`RayEngine::GetInitialFormat(direction, format)` counts enabled `kStreamInterface` records matching the requested direction and sets channel count to twice that count. It also subtracts one input interface for nonzero `RayDeviceType()` variants.

For the standard Mbox 2, `RayDeviceType()` returns 0. With default AC3-off preferences:
- output direction 0: interface 2 only → 2 channels;
- input direction 1: interfaces 4 and 5 → 4 channels.

This agrees with the standard Mbox 2's physical 2-out / 4-in capability and resolves the earlier ambiguity about whether the legacy driver intended all four stream interfaces to be enabled together. It does not imply all four interface services are actively streaming: interface 3 is the alternate output path and is disabled in the default mode.

## 4. Alternate-info table and AC3 caveat

`GetAlternateSettingInfo()` searches `kAltInfo`, a 12-record table with 28-byte records. The visible records cover interfaces 2–5 at alternate settings 0, 2 and 3.

The selector has an AC3 branch that returns alternate 6, and `IsInterfaceEnabled()` then enables only interface 3. However, the 12-record `kAltInfo` table inspected so far contains records for alternates 0, 2 and 3, not 6. This is an unresolved inconsistency in the AC3-specific path. Do not treat alternate 6 as a valid supported configuration until its handling is reconciled. It does not affect the default AC3-off standard Mbox 2 path.

## 5. Linux cross-check correction

The Linux Mbox 2 quirk sets alt 2 for its playback and capture interfaces. The original driver's preference logic shows:
- alt 2 corresponds to the S/PDIF clock-source preference;
- alt 3 corresponds to the default Internal clock-source preference.

This does not prove that Linux's alt-2 configuration is wrong: Linux may select a different clock mode or use a different policy. It does prove that alt 2 is not a safe substitute for the original driver's default internal-clock selection. The two source paths must remain distinct until their clock-source behaviour is reconciled.

## 6. What remains to decode

1. Decode all 12 `kAltInfo` records field-by-field and map the endpoint address, interface, alternate, format and service properties for interface 2/4/5 at alt 3.
2. Confirm the endpoint-specific sample-rate `SET_CUR` requests made for the default internal-clock alt-3 path.
3. Reconcile the AC3/alt-6 inconsistency without assuming a missing table record.
4. Identify any vendor-specific request or later stream-start action that actually changes the Mbox LEDs.
5. Keep all hardware work blocked until modern ownership of interfaces 2/4/5 is established without seize and the earlier changed USB session identity is understood.

No USB request, alternate-setting change, reset, re-enumeration, `usbaudiod` stop, seize operation or SIP/security change is authorised by this note.


## Addendum — AC3 alt-6 path fails legacy table lookup

The descriptor contains interface 3 alt 6, but the exact original driver's `kAltInfoCount` is 12 and its table has only alt 0, 2 and 3 records for interfaces 2–5. `GetAlternateSettingInfo()` returns false for interface 3 / alt 6, and `MaudioShDrRayUsbInterfaceService::SetAlternateSetting()` returns an error on that false result. `CommonConfigureSteps()` propagates the error. Thus the AC3 preference path is not resolvable in this binary's normal engine-init path, despite the descriptor's alt-6 record. Do not infer a missing table record or enable AC3 without independent protocol evidence. See `research/ac3-alt6-driver-table-inconsistency-2026-12-15.md`.
