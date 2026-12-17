# Sample-rate, clock and USB stream control

**Research update: 13 November 2026**

## Scope and evidence

This note records static analysis of the original Digidesign Mbox 2 Mavericks kernel extension:

`/System/Library/Extensions/DigidesignMbox2.kext/Contents/MacOS/DigidesignMbox2`

The inspected binary is the x86_64 Mbox 2 driver version 10.3.9f4 (short version 10.3.9.12) from the known-working OS X Mavericks 10.9.5 reference installation.

The findings below are based on symbol inspection, disassembly and examination of the relevant Apple USB headers. They describe code paths and constructed requests; they do not establish successful audio operation on modern macOS. Addresses are specific to this binary and must not be assumed stable across driver builds.

Evidence labels:
- **Confirmed in disassembly** — directly visible in the inspected machine code or data.
- **Strong indication** — the code strongly supports the interpretation, but a relevant API mapping or runtime result is not yet confirmed.
- **Open** — further disassembly, descriptor capture or hardware testing is required.

## 1. Supported sample-rate selection

**Confirmed in disassembly**

- The driver's `kValidSampleRate` table contains two entries: **44,100 Hz** and **48,000 Hz**.
- The table count is 2.
- `GetMinSampleRateFromPrefSettings` at `0xc1aa` returns 8,000 Hz.
- `GetMaxSampleRateFromPrefSettings` at `0xc190` returns 48,000 Hz.
- The 8,000–48,000 Hz values are preference/configuration bounds, not a list of rates the hardware supports.
- `GetClosestValidSampleRate` at `0x6a14` searches the valid-rate table for the closest supported value, then checks that result against the current configuration's permitted range.

The current static evidence therefore identifies 44.1 and 48 kHz as the driver's explicit valid sample rates. It does not yet establish every supported combination of sample rate, bit depth, clock source and stream mode.

## 2. Engine-level sample-rate reconfiguration

**Confirmed in disassembly**

Relevant routines include:

| Routine | Address | Observed role |
|---|---:|---|
| `RayEngine::SetSampleRate` | `0xc038` | Coordinates engine and active-stream changes |
| `CalculateBufferSizeInSampleFrames` | `0x75fa` | Calculates buffer sizing from rate information and another parameter |
| `setSampleRate` | `0x6b60` | Validates/reconciles a requested rate and updates engine state |
| `CommonConfigureSteps` | `0x6d28` | Runs engine and stream configuration calls |
| `SetConfiguration` | `0x7028` | Coordinates configuration changes |
| `DoSetConfiguration` | `0x708a` | Applies configuration to the two stream directions |
| `FixConfigurationSampleRate` | `0x6f98` | Constrains a rate to the current configuration range |

The `RayEngine::SetSampleRate` path recalculates buffer sizing, updates engine state and walks active stream objects. It sets external-rate mode on active streams and calls stream virtual methods at offsets `+0xb70` and `+0xb58`; on success it calls an engine virtual method at `+0xb68`.

The identities of those three virtual methods have not yet been resolved. The exact meaning of the extra parameter used in buffer-size calculation also remains open.

The configuration path handles two stream directions and can invoke firmware-handshake logic while changing configuration. It also contains a special controller-mode branch that changes device/interface state. The full semantics of that branch are not yet established.

## 3. USB endpoint sampling-frequency requests

**Confirmed in disassembly**

Two methods in `MaudioShDrRayUsbInterface` construct USB control requests:

| Method | Address | Request fields |
|---|---:|---|
| `SetSampleRate` | `0x1982` | `bmRequestType=0x22`, `bRequest=0x01`, `wValue=0x0100`, `wIndex=endpoint address`, `wLength=3` |
| `GetSampleRateFromInterface` | `0x1b14` | `bmRequestType=0xA2`, `bRequest=0x81`, `wValue=0x0100`, `wIndex=endpoint address`, `wLength=3` |

The endpoint address is obtained from the endpoint descriptor. The set path sends a three-byte sample-frequency value; the get path requests three bytes and copies the returned value into its output structure.

The set routine also checks the interface's streaming state. If the state equals 2, it refuses the change, logs that the sample rate cannot be changed while streaming, waits, and returns an error. After a successful request it caches rate and timing-related state and performs further interface reconfiguration.

**Strong indication:** the request types and request codes match USB Audio Class endpoint sampling-frequency controls:
- `0x22 / 0x01` is class-specific endpoint `SET_CUR`.
- `0xA2 / 0x81` is class-specific endpoint `GET_CUR`.

This demonstrates use of the USB Audio Class-style sampling-frequency control convention. It does **not** establish that the entire Mbox 2 is a standard USB Audio Class device; the driver also contains Digidesign-specific initialisation and vendor requests.

### Apple USB API mapping remains open

The Apple Mavericks headers show:
- `IOUSBInterface::DeviceRequest(IOUSBDevRequest *)`, for a control request on the device's default control pipe (endpoint zero).
- `IOUSBPipe::ControlRequest(IOUSBDevRequest *)`, for a control request through a pipe.

The disassembled request fields are consistent with an `IOUSBDevRequest` structure. However, inspecting the header declarations alone does not identify the exact virtual method called by the driver's indirect call at vtable offset `+0x8e8`. The object/register used at that call and the relevant vtable layout still need to be resolved. Do not document `+0x8e8` as either named API until that mapping is proven.

## 4. External sample-rate detection and clock tracking

**Confirmed in disassembly**

The external-rate path spans the engine, active streams, stream services and USB-interface objects:

- `SetSampleRateFromUsbFrameListHandler` in the engine is at `0x7546`.
- `SetSampleRateFromUsbFrameListHandlerAction` is at `0x6ce4`.
- The service-side frame-list handler stores incoming rate information and dispatches work to the engine.
- `AsyncRead::SetExternalSampleRate` at `0x3afc` forwards rate information only under particular controller and enable-state conditions.
- `AsyncFeedback::SetExternalSampleRate` at `0xd14c` copies rate information into feedback state.
- `ProcessFeedbackData` at `0xd1ae` performs fixed-point calculations.
- `CheckForSampleRateChange` at `0xd206` compares feedback values and applies a stability/debounce check before accepting a change.
- `RayEngine::SetPrimaryInterfaceForExternalSampleRateChanges` at `0xbf54` selects the relevant stream service path.
- `RayEngine::ActivateExternalSampleRateController` at `0xbbd0` and the stream/service methods forward controller state to active interfaces.

The underlying USB-interface method stores the controller enum at object offset `+0x10c`; the external sample-rate mode is stored at `+0x110`. These methods store control state and do not themselves issue a USB request.

The service classification code identifies asynchronous, asynchronous-write, adaptive-read and virtual service categories. Type 6 is explicitly asynchronous-write; type 3 is explicitly adaptive-read. Type 5 falls within the asynchronous range, but its more specific identity should remain provisional until the relevant service class is fully mapped.

**Open:** the numeric meaning of the controller enum, the units/scaling of the feedback calculations, the exact stability threshold, and the mapping of these paths to the physical S/PDIF input/output are not yet established. Do not equate the legacy utility's “locked” indicator with confirmed S/PDIF clock lock.

## 5. Stream interfaces, alternate settings and AC-3 preference

The driver has a four-entry stream-interface table containing interface numbers **2, 3, 4 and 5**. Its alternate-setting lookup table contains 12 records, each 28 bytes long. The records cover alternate settings 0, 2 and 3 for those interfaces; alternate setting 1 does not appear in this driver's lookup table. That does not prove it is absent from the device's raw USB descriptors.

`RayEngine::GetAlternateSetting` at `0xc2d0` selects:
- alternate setting 6 when the AC-3 preference is enabled;
- otherwise alternate setting 2 when the clock-source preference byte equals 1;
- otherwise alternate setting 3.

The preference data is a two-byte structure stored at device offset `+0x158`:
- byte 0 is read as the clock-source preference;
- byte 1 is read as the AC-3 preference.

The preference-data handler requires exactly two bytes and calls back into the engine to reconfigure.

The AC-3 preference changes more than a simple PCM bit-depth setting:
- `IsInterfaceEnabled` enables only interface 3 when AC-3 is selected; otherwise its bitmask enables interfaces 2, 4 and 5.
- `IsEnabledForInput` returns false when AC-3 is selected.
- `IsEnabledForOutput` returns true.
- `IsBitDepth16` follows the AC-3 preference; `IsBitDepth24` is its inverse.
- The initial-format routine changes format depth and channel-count calculations according to the enabled interfaces and direction.

The live Mavericks interface state observed during earlier inspection had interfaces 2, 4 and 5 at alternate setting 3, while interface 3 was idle at alternate setting 0. This is consistent with the non-AC-3 path described by the static code. The AC-3 alternate-setting-6 path has not yet been validated against a complete live descriptor capture or a hardware test.

The clock-source selector values are now resolved by the `RayEngine::CreateControls()` labels and the preference initialisation path (see `research/standard-mbox2-default-altsetting-and-interface-selection-2026-12-15.md`): value 0 is **Internal** and value 1 is **S/PDIF**. The default preference bytes are zeroed during `RayPrefData::init()`, so the standard Mbox 2 default is Internal clock / AC3 off, selecting alternate setting 3. Changing the clock source to S/PDIF selects alternate setting 2. This identifies the selector labels and alternate-selection behaviour; it does not prove S/PDIF signal lock or successful external-clock tracking.

## 6. Relationship to device initialisation

The separate `FirmwareHandshake` routine at `0x4fc6` sends a vendor-specific control request:

| Field | Value |
|---|---:|
| `bmRequestType` | `0xC0` |
| `bRequest` | `0x85` |
| `wValue` | Boolean argument + 1 |
| `wIndex` | `0x0001` |
| `wLength` | 1 |

It polls a one-byte response, retrying when the response equals 1. This is distinct from the three-byte endpoint sampling-frequency requests described above. The common presence of USB control transfers does not make these protocols interchangeable.

## 7. Current conclusions

The original driver is not simply advertising a fixed audio format. It has a layered configuration mechanism:

1. It chooses a supported sample rate from an explicit 44.1/48 kHz table.
2. It reconciles that rate with the current configuration's permitted range.
3. It coordinates buffer and stream reconfiguration in the audio engine.
4. It uses USB endpoint sampling-frequency control requests to set and read back a rate.
5. It has separate feedback and frame-list paths for detecting and tracking an external rate.
6. It selects stream-interface alternate settings according to clock and AC-3 preferences.

This is a substantial improvement in our understanding of the original driver. It is still static reverse-engineering evidence, not a working modern driver or proof of successful input/output audio.

## 8. Next investigation steps

1. Resolve the object and vtable behind the indirect call at `+0x8e8`; identify the exact Apple USB request method.
2. Map the engine virtual calls at `+0xb40`, `+0xb68`, `+0xb70`, `+0xb58`, `+0xc30`, `+0xcc0` and the relevant configuration slots.
3. Capture complete raw USB descriptors for interfaces 2–5, including endpoint addresses, directions, transfer types, packet sizes and alternate-setting-specific details.
4. Decode the three-byte sample-rate representation and feedback fixed-point units.
5. Determine the meanings of the clock-source and external-controller enum values.
6. Correlate static findings with observable behaviour on the working Mavericks system, including actual internal/external clock changes and audio streaming.
7. Only then translate the confirmed behaviour into the modern macOS driver and control-utility design.


## 9. Clock-selector preference propagation — 17 December 2026

**New evidence from the original Mavericks binary**

A further disassembly pass traced how the two-byte preference structure reaches the engine's selector control and how the external sample-rate-controller state is forwarded. The following addresses are specific to the inspected 10.3.9f4 x86_64 binary.

### Clock selector update

- `RayEngine::SetPreferenceData(PreferenceData*)` at `0xbb1e` stores the preference-data pointer through `RayPrefData::SetPreferenceDataPtr` at engine offset `+0x178`, obtains the clock-source value through `RayPrefData::GetClockSource`, creates an `OSNumber`, and updates the object at engine offset `+0x190` through a virtual call at vtable offset `+0x980`.
- The object at `RayEngine+0x190` is created during engine initialisation by `IOAudioSelectorControl::create` at approximately `0xba85`; the returned pointer is stored at `+0x190`.
- The selector is given the label `Internal`; the standard Mbox 2 path also adds `S/PDIF`.
- The selector registers `RayUserClientDevice::clockSourceChangeHandler(IOService*, IOAudioControl*, int, int)` as its change handler.
- `RayUserClientDevice::clockSourceChanged(IOAudioControl*, int, int)` at `0xaa4c` copies the current 16-bit preference word from device offset `+0x158`, replaces its low byte with the new selector value, and invokes the device's virtual method at vtable offset `+0xaa8` with the updated two-byte preference data.
- `RayUserClientDevice::UcSetPreferenceDataPerform` at `0xa91e` validates a two-byte input, updates the stored preference word at `+0x158`, iterates the engine collection at device offset `+0xb0`, and calls `RayEngine::SetPreferenceData` on each `RayEngine`.

This establishes the preference/selector propagation path in the original driver. It does not, by itself, identify the physical meaning of each clock enum value or prove S/PDIF lock.

### External sample-rate-controller forwarding

The forwarding chain is confirmed at the method level:

1. `RayEngine::ActivateExternalSampleRateController(ExternalSampleRateController)` at `0xbbd0` iterates the stream collection at engine offset `+0x128`, selects `MaudioShDrRayUsbStream` objects, checks `IsAsynchronous()`, and forwards the controller value to qualifying streams.
2. `MaudioShDrRayUsbStream::ActivateExternalSampleRateController(ExternalSampleRateController)` at `0x9126` iterates the interface-service collection at stream offset `+0x150`, selects `MaudioShDrRayUsbInterfaceService` objects, checks `IsActive()`, and forwards the value to active services.
3. The exact service method is present in the symbol table as `MaudioShDrRayUsbInterfaceService::ActivateExternalSampleRateController(ExternalSampleRateController)` at `0x46dc`.
4. The base interface method is also present as `MaudioShDrRayUsbInterface::ActivateExternalSampleRateController(ExternalSampleRateController)` at `0x2296`.

The final service-method body at `0x46dc` has **not yet been captured**. A first extraction attempt used an incorrect mangled symbol spelling and returned no disassembly. A subsequent `nm -an | c++filt` query confirmed the demangled symbol names and addresses above. Therefore, the exact service-level behaviour and whether it performs any USB operation remain open.

### Important distinction

The selector-control update in `RayEngine::SetPreferenceData` and the external-controller forwarding chain are related parts of the clock/rate architecture, but they are not yet proven to be the same operation. In particular, do not infer that changing the selector directly issues a USB request. The earlier analysis of `UcSetPreferenceDataPerform` also identified an indirect engine call at vtable offset `+0xc30`; its identity and relationship to controller activation still need to be mapped.

### Next targeted extraction

On the Mavericks reference machine, extract the method using the confirmed symbol address/name, rather than the previously mistyped mangled name. The next method to inspect is `MaudioShDrRayUsbInterfaceService::ActivateExternalSampleRateController(ExternalSampleRateController)` at `0x46dc`. The base interface implementation at `0x2296` is the next comparison point.


## 10. Correction — clock-source selector values resolved (17 December 2026)

The earlier statement in section 5 that the clock-source enum meanings were unresolved is superseded by the 15 December vtable/control-label analysis:

- `RayEngine::CreateControls()` creates the selector with labels `Internal` and `S/PDIF`.
- The selector's value 0 maps to `Internal`; value 1 maps to `S/PDIF`.
- `RayPrefData::init()` zeroes the two-byte preference structure on the normal engine-init path, so the standard Mbox 2 default is Internal / AC3 off.
- `RayEngine::GetAlternateSetting()` selects alt 3 for Internal and alt 2 for S/PDIF when AC3 is off.
- The two-byte preference update path copies the new selector value into byte 0 while preserving byte 1 (the output-AC3 preference).

This resolves the clock-source selector labels and the corresponding alternate-setting choice. It does **not** resolve the numeric `ExternalSampleRateController` enum, the service-level implementation at `0x46dc`, the identity of the engine virtual call at `+0xc30`, or whether an external S/PDIF signal is actually locked.

The earlier selector update and controller-forwarding paths must remain distinct until the `+0xc30` call target and the service method are decoded. No claim is made here that changing the selector directly issues a USB request.


## 11. External-controller service forwarding resolved — 17 December 2026

**New evidence from the original Mavericks binary**

The service-level method at `0x46dc` was not displayed by the earlier `otool -tvV` extraction, despite being present in the symbol table. Inspection of the raw `__TEXT,__text` bytes around the address establishes its implementation.

### Service method at 0x46dc

The bytes decode as:

```asm
00000000000046dc  pushq %rbp
00000000000046dd  movq  %rsp, %rbp
00000000000046e0  movq  0x20(%rdi), %rdi
00000000000046e4  testq %rdi, %rdi
00000000000046e7  je    0x46ef
00000000000046e9  popq  %rbp
00000000000046ea  jmp   0x2296
00000000000046ef  popq  %rbp
00000000000046f0  retq
```

The method obtains the underlying interface pointer from service-object offset `+0x20`. If it is null, it returns. Otherwise it tail-calls `MaudioShDrRayUsbInterface::ActivateExternalSampleRateController(ExternalSampleRateController)` at `0x2296`.

The base method at `0x2296` is:

```asm
0000000000002296  pushq %rbp
0000000000002297  movq  %rsp, %rbp
000000000000229a  movl  %esi, 0x10c(%rdi)
00000000000022a0  popq  %rbp
00000000000022a1  retq
```

It stores the controller enum argument at underlying interface-object offset `+0x10c`.

**Confirmed conclusion:** the service method is a null-checked forwarding wrapper. Together with the previously inspected engine and stream methods, this establishes that the external-controller activation chain propagates a controller-state value through the active asynchronous stream services to the underlying USB-interface objects. The inspected methods in this chain store/forward state; they do not themselves construct or submit a USB request.

### Correction to the +0xc30 vtable-call interpretation

The `RayEngine` vtable symbol is at `0x264b0`; its address point is `0x264c0`. The indirect call at vtable byte offset `+0xc30` reads the entry at `0x270f0`. The eight bytes there are:

```
e0 c5 00 00 00 00 00 00
```

This resolves to `RayEngine::GetPreferenceObjectPtr()` at `0xc5e0`, whose body returns the address `RayEngine+0x178`. Therefore the `+0xc30` call in `UcSetPreferenceDataPerform` is a preference-object accessor, not the external-controller activation method and not a USB operation.

The adjacent method `RayEngine::GetExternalSampleRateController()` at `0xc5ee` reads controller-related state from the preference object at `+0x178`; this is a separate method.

### Evidence boundary and remaining work

This resolves the service forwarding behaviour and corrects the earlier unresolved `+0xc30` interpretation. It does not establish what causes the stored controller state to be consumed later, what the enum values mean, or whether a later configuration/stream path sends a USB request in response.

The next investigation should trace reads of the underlying interface object's `+0x10c` controller field and determine where that state changes USB/interface configuration. Do not infer a USB transfer from the forwarding chain alone.


## 12. Normal stream sample-rate path resolved — 17 December 2026

**New evidence from vtable data and disassembly of the original Mavericks binary**

The normal stream-to-USB-interface sample-rate path is now traced through to the concrete interface method. This closes the previously missing method-identity link between the interface service and the USB-interface implementation.

### Confirmed call chain

1. `MaudioShDrRayUsbStream::SetSampleRate(_IOAudioSampleRate const*)` at `0x8cf6` is the stream-level entry point.
2. `MaudioShDrRayUsbInterfaceService::SetSampleRate(_IOAudioSampleRate const*)` at `0x4342` obtains the underlying interface pointer from service-object offset `+0x20`, checks it for null, and dispatches through the interface vtable at byte offset `+0x8d8`. A null pointer returns `0xe00002bc`.
3. The interface vtable symbol is at `0x1e220`; its callable address point is `0x1e230` (the two preceding words are vtable metadata).
4. Adding the dispatch offset gives `0x1e230 + 0x8d8 = 0x1eb08`. The pointer stored at `0x1eb08` is `0x1982`.
5. The symbol table identifies `0x1982` as `MaudioShDrRayUsbInterface::SetSampleRate(_IOAudioSampleRate const*)`.

The raw `__DATA,__const` bytes around the relevant entries include:

```
000000000001eaf0 c8 1b 00 00 00 00 00 00 4c 18 00 00 00 00 00 00
000000000001eb00 4a 19 00 00 00 00 00 00 82 19 00 00 00 00 00 00
```

The relocation table independently marks the pointer at `0x1eb08` as an unsigned quad relocation against `__TEXT,__text`. This supports the vtable target identification; it is not an inference from the call name alone.

### USB request constructed by the final method

The resolved interface method at `0x1982` constructs the endpoint sampling-frequency request with:

| Field | Value |
|---|---:|
| `bmRequestType` | `0x22` |
| `bRequest` | `0x01` |
| `wValue` | `0x0100` |
| `wIndex` | Endpoint address from the endpoint descriptor |
| `wLength` | 3 bytes |

This is the same request previously identified in section 3. The new result establishes that the service's `+0x8d8` dispatch reaches that exact implementation.

### What is now established, and what is not

**Confirmed in static analysis:** the ordinary stream sample-rate path reaches `MaudioShDrRayUsbInterface::SetSampleRate` at `0x1982`, which constructs the three-byte endpoint sampling-frequency control request described above.

**Still open:** the exact construction/byte order of the three-byte payload must be checked in the method body before attempting to reproduce the request. The endpoint address must also come from the correct live descriptor/alternate-setting context. Static disassembly does not prove that this request succeeds on the user's device or that submitting it through a modern user-space process is safe.

### Next investigation

Inspect the payload-building instructions in `MaudioShDrRayUsbInterface::SetSampleRate` at `0x1982`, including the source fields, integer conversion, byte order, and any bounds/state checks. Then review the existing non-seizing USB access path and descriptor mapping before considering a controlled hardware test. Do not test by claiming/seizing interfaces, evicting `usbaudiod`, resetting the device, or sending a guessed payload.
