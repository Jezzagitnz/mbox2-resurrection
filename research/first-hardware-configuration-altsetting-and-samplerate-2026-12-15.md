# First hardware-changing operations in the original boot path — 15 December 2026

## Executive finding

The first concrete hardware-changing stage after the original driver's firmware polling routine is now identified in the static call graph:

**`RayEngine::initHardware()` reaches `MaudioShDrRayUsbEngine::CommonConfigureSteps()`, which selects alternate settings for the enabled stream interfaces and then sets the endpoint sample rate.**

The exact internal vtable targets and the call order are resolved from the original binary. The endpoint sample-rate operation builds a USB Audio Class endpoint `SET_CUR` request and sends it synchronously through the underlying `IOUSBInterface::DeviceRequest` call path.

This is the first confirmed device-configuration sequence in the original audio-engine initialisation path. It is distinct from the earlier one-byte `FirmwareHandshake(false)` polling call and from the later isochronous streaming start.

## Exact binary identity and evidence

All findings below are from private static reports generated from the archived Mavericks x86_64 kext. The binary SHA-256 is `7dd2fb0d19b80aa3615aa72866c00a98345fbc6e3e375e70d9cbca6411539f9d`, matching the recorded 10.9.5 reference.

No executable was run or loaded, no USB device was accessed, and no hardware state was changed. The raw binary and full disassembly remain in the private archive; only interpreted findings and addresses are recorded here.

## 1. Exact `CommonConfigureSteps` vtable mapping

The `RayEngine` vtable symbol is at `0x264b0`; its Itanium ABI address point is `0x264c0`. The exact vtable bytes and symbol table resolve the methods used by `CommonConfigureSteps()`:

| Slot | Target | Function |
|---|---:|---|
| `+0xc18` | `0xc2d0` | `RayEngine::GetAlternateSetting(formatIn, formatOut, sampleRate)` |
| `+0xc38` | `0xc312` | `RayEngine::SetAlternateSetting(unsigned short)` |
| `+0xc48` | `0xbf54` | `RayEngine::SetPrimaryInterfaceForExternalSampleRateChanges()` |
| `+0xc50` | `0xc038` | `RayEngine::SetSampleRate(sampleRate)` |
| `+0xcd0` | `0x76fc` | `MaudioShDrRayUsbEngine::FinalizeBuffers()` |
| `+0xc10` | `0xc4e6` | `RayEngine::EnableDisableStreams()` |
| `+0xc80` | `0x6d28` | `MaudioShDrRayUsbEngine::CommonConfigureSteps()` |
| `+0xc88` | `0x69fa` | `MaudioShDrRayUsbEngine::GetInitialSampleRate()` |
| `+0xc68` | `0xc402` | `RayEngine::GetFramesPerBuffer()` |

The same audit resolved the base `IOAudioEngine` vtable relocations used by `RayEngine::initHardware()`:

- `+0xb00` is `IOAudioEngine::beginConfigurationChange()`.
- `+0xb08` is `IOAudioEngine::completeConfigurationChange()`.
- `+0xa00` is `IOAudioEngine::addAudioStream()`.

The engine also pauses/resumes through its corresponding engine methods around this configuration transaction.

## 2. CommonConfigureSteps order

The function at `0x6d28` performs the following ordered operations:

1. Calls `GetAlternateSetting(inputFormat, outputFormat, sampleRate)`.
2. If no valid alternate setting is returned, exits with an error.
3. Calls `SetAlternateSetting(0)`.
4. If that succeeds, calls `SetAlternateSetting(selectedAlternateSetting)`.
5. Calls `SetPrimaryInterfaceForExternalSampleRateChanges()`.
6. If a sample-rate structure was supplied, calls `SetSampleRate(sampleRate)`.
7. Obtains the input and output `MaudioShDrRayStream` objects and checks their type/readiness.
8. Applies the requested stream format and external sample-rate mode to the relevant streams.
9. Calls `FinalizeBuffers()` after the stream formats/configuration have been applied.
10. Returns the first nonzero IOReturn-style failure or zero on success.

The initial sample-rate helper at `0x69fa` sets `0xbb80` (48,000) with a zero fractional component. The initial engine setup therefore requests 48 kHz unless an earlier preference/configuration path changes the arguments.

## 3. Alternate-setting operation

`RayEngine::SetAlternateSetting()` at `0xc312`:

- iterates the four records in `kStreamInterface`;
- obtains each interface service through `GetInterfaceService(interfaceNumber)`;
- checks `RayPrefData::IsInterfaceEnabled(interfaceNumber)`;
- passes the requested alternate setting to enabled interfaces;
- passes alternate setting zero to disabled interfaces;
- stops and returns the first nonzero error.

Because `CommonConfigureSteps()` calls this method first with zero and then with the selected setting, the original sequence explicitly places all four stream interfaces at alternate zero before applying the selected alternate to enabled interfaces.

The service method `MaudioShDrRayUsbInterfaceService::SetAlternateSetting()` first calls `GetAlternateSettingInfo(interfaceNumber, alternateSetting, ...)` and checks the expected descriptor information. It then delegates to the underlying interface wrapper's `SetAlternateInterface()`.

The wrapper method at `0x22a2` performs:

1. `IOUSBInterface::open(this, 0, NULL)`-shaped call (Boolean result checked);
2. `IOUSBInterface::SetAlternateInterface(alternateSetting)`;
3. `IOUSBInterface::close(this, 0)`.

The call uses ordinary open/close options; no seize flag is passed. The exact public `IOUSBInterface` API exposes `SetAlternateInterface(UInt8)`; its method signature matches the observed receiver and arguments. The exact Mavericks vtable implementation address is not copied into this public note.

## 4. Endpoint sample-rate request

`RayEngine::SetSampleRate()` at `0xc038` calculates the buffer size in sample frames, iterates the two stream objects, and delegates sample-rate/buffer changes to the stream objects. The interface services eventually call `MaudioShDrRayUsbInterface::SetSampleRate()` at `0x1982`.

That method builds this endpoint request from the selected sample rate and the endpoint descriptor:

| Field | Value |
|---|---|
| `bmRequestType` | `0x22` — host-to-device, class, endpoint recipient |
| `bRequest` | `0x01` — `SET_CUR` |
| `wValue` | `0x0100` — sampling-frequency control selector 1, channel 0 |
| `wIndex` | endpoint address read from the endpoint descriptor |
| `wLength` | `3` |
| data | three low-order bytes of the sample rate, little-endian |
| completion | null; synchronous call path |

At 48 kHz the three-byte payload is `80 BB 00`.

The call site passes the request structure and a null completion pointer to the underlying `IOUSBInterface` vtable slot `+0x8e8). The public `IOUSBInterface::DeviceRequest(IOUSBDevRequest *, IOUSBCompletion *)` API has the exact argument shape and sends a request on the default control pipe. This is the best-supported method identity for the slot; exact 10.9.5 vtable-slot proof remains a separate check.

The companion `GetSampleRateFromInterface()` method constructs the corresponding endpoint `GET_CUR` request:

- `bmRequestType=0xa2`
- `bRequest=0x81`
- `wValue=0x0100`
- `wIndex=endpoint address`
- `wLength=3`

This reads the current endpoint sampling frequency. It is not the same as the Mavericks firmware readiness handshake.

## 5. Interface-service construction versus actual device configuration

The earlier `CreateAudioInterfaceServices()` stage constructs four interface-service objects for interfaces 2, 3, 4 and 5. Each service:

- stores the engine and `IOUSBInterface` references;
- reads the interface number;
- obtains the engine's frames-per-buffer value;
- allocates its sample buffer;
- obtains the alternate-setting information;
- creates the appropriate interface implementation (`AdaptiveRead`, `AdaptiveWrite`, `AsyncRead`, or `AsyncWrite`).

The base `MaudioShDrRayUsbInterface::initWithStruct()` retains the `IOUSBInterface` object and initialises internal state/synchronisation. It does not itself call `SetAlternateInterface` or issue the endpoint sample-rate request.

The actual alternate-setting and endpoint-rate operations occur later in `CommonConfigureSteps()`.

## 6. Streaming start is later

The service wrapper's `Start()` delegates to the underlying interface implementation's Start method. The stream class has a separate `Start()` path and a wait-for-streaming-start thread. These are not the same as constructing interface services or completing the initial configuration transaction.

Therefore the original driver has distinct phases:

1. interface-service construction;
2. alternate-setting and endpoint sample-rate configuration;
3. stream-format/buffer finalisation and audio-engine registration;
4. actual streaming start when the audio engine is started.

This distinction is important when defining the modern boot milestone. Reaching phase 2/3 is not proof that isochronous audio transfers are running.

## 7. LED/readiness status

The static call graph now identifies the first concrete hardware configuration operations, but it still does not identify an explicit LED-control request or prove which operation changes the Mbox LEDs.

The best next static checks are:

- resolve `RayEngine::GetAlternateSetting()` at `0xc2d0` and the `kStreamInterface`/alternate-setting tables to determine the exact alternate chosen for the standard Mbox 2 at 48 kHz;
- inspect the exact interface-specific subclasses' initialisation and start methods;
- identify all USB control-request call sites and distinguish standard audio class requests from vendor-specific device/LED commands;
- trace the first streaming start and any LED observation from a known-working Mavericks runtime.

Do not assume the alternate-setting change or sample-rate request alone causes the LED transition.

## 8. Modern macOS safety implications

The original kext uses ordinary `IOUSBInterface` open/set-alternate/close and synchronous control requests. This does not justify sending those operations from the modern user-space process while `usbaudiod` owns interfaces 1–5.

No seize/force-open fallback is acceptable. The modern implementation must establish ordinary, supported access and ownership for the relevant interfaces before any such operation is considered. The earlier modern polling attempt ended with `kIOReturnNoDevice` and a changed USB session identity; that issue remains unresolved.

No hardware request, alternate-setting change, SET_CONFIGURATION, reset, re-enumeration, `usbaudiod` stop, or seize operation is authorised by this research note.

## References

- Apple `IOUSBInterface` class documentation, including `DeviceRequest(IOUSBDevRequest *, IOUSBCompletion *)` and `SetAlternateInterface`: https://developer.apple.com/documentation/kernel/iousbinterface
- The private static audit artifacts are retained in the private archive repository for three days; the original binary and full disassembly remain private.


## Addendum — standard Mbox 2 default path resolved

The default preference bytes are zeroed by `RayPrefData::init()`: clock source 0 = Internal and AC3 output disabled. `GetAlternateSetting()` therefore returns alt 3 for the standard Mbox 2 default. Clock source value 1 (S/PDIF) selects alt 2. The default enabled-interface mask `0x34` selects interfaces 2, 4 and 5; interface 3 is disabled. `GetInitialFormat()` derives two output channels and four input channels for standard device type 0. The Linux quirk's alt-2 choice is therefore not the original driver's default Internal-clock setting. Full details: `research/standard-mbox2-default-altsetting-and-interface-selection-2026-12-15.md`.


## Addendum — interface factory and actual alternate-setting call path

A further private static pass resolved the service dispatch in `MaudioShDrRayUsbInterfaceService::SetAlternateSetting()`:

1. It obtains the 28-byte `AlternateSettingInfo` record for the requested interface/alternate.
2. It compares the record's `InterfaceType` (record offset +12) and `EndianType` (offset +8) with the current interface wrapper configuration.
3. If either differs, it recreates the correct subclass through `CreateAudioInterface()`.
4. After successful reuse or recreation, it calls the wrapper's virtual `SetAlternateSetting(alternate)` at slot `+0x890`.
5. The subclass-specific implementation calls the base `MaudioShDrRayUsbInterface::SetAlternateInterface()`, which performs ordinary `IOUSBInterface::open(client, 0, NULL)`, `IOUSBInterface::SetAlternateInterface(alternate)`, and `IOUSBInterface::close(client, 0)`.
6. The subclass then obtains/retains the pipe object(s) required for that alternate setting. The AsyncWrite implementation has an additional pipe path for its feedback endpoint; AdaptiveRead uses its own data pipe path.

This closes the apparent gap in the earlier control-flow reading: the mismatch branch jumps into the shared factory-call block, then falls through to the same wrapper `SetAlternateSetting()` dispatch after the new subclass has been created. The selected alternate is therefore applied after wrapper recreation.

For the standard Mbox 2 default alt-3 records:
- interface 2 has `InterfaceType=6`, `EndianType=0` → `AsyncWrite`;
- interfaces 4 and 5 have `InterfaceType=3`, `EndianType=0` → `AdaptiveRead`;
- interface 3 is disabled by the default preference mask.

The alt-0 records use InterfaceType 4 for interfaces 2/3 and type 3 for interfaces 4/5, with EndianType 1. The selected alt-2 and alt-3 records use the same class/endian combinations; their alternate number differs.

The actual endpoint address is not hard-coded in this table. After selecting the alternate, the subclass obtains the pipe object from the `IOUSBInterface`; the sample-rate setter later reads the endpoint descriptor's `bEndpointAddress` and uses it as `wIndex` in the endpoint `SET_CUR` request. Thus the precise endpoint address for alt 3 still requires a descriptor capture for that alternate.

This confirms the hardware configuration order: alt 0 on all four stream interfaces; selected alt 3 on enabled interfaces 2, 4 and 5; pipe acquisition; endpoint sample-rate `SET_CUR`; stream format/buffer finalisation. It still does not identify the LED trigger.


## Addendum — descriptor confirms default alt-3 endpoints

The complete 646-byte configuration descriptor was already captured and parsed in the 19 November record (`research/usb-control-transfer-session-2026-11-19.md`). For the standard default alt-3 path, the active endpoints are interface 2 OUT `0x03` (296-byte isochronous playback), interface 2 IN `0x83` (3-byte isochronous feedback), interface 4 IN `0x85` (296-byte isochronous capture), and interface 5 IN `0x86` (296-byte isochronous capture). Interface 3 remains disabled by the default mask. The exact sample-rate SET_CUR target set still needs confirmation; the feedback endpoint `0x83` must not be assumed to receive a sample-rate request.


## Addendum — sample-rate request targets resolved

The normal engine path iterates active streams and their active interface services. In the standard default alt-3 mode it sends endpoint SET_CUR to data endpoints `0x03`, `0x85`, and `0x86`. The interface-2 feedback endpoint `0x83` receives external-rate information through the feedback helper, not the ordinary data-pipe sample-rate SET_CUR. See `research/standard-mbox2-default-sample-rate-request-targets-2026-12-15.md`.
