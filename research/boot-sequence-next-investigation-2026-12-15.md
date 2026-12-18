# Boot-sequence investigation — corrected next target (15 December 2026)

## Executive correction

The separate `DigiHandshake::Do(int)` routine at `0x9f66` is **not established as part of device boot or firmware initialisation**. The 25 November reverse-engineering record states that:

- `HandleDigiHandshakeProperty` at `0x9f00` handles the `LatencyProfiler` property;
- it parses a numeric suffix and calls `DigiHandshake::Do(int)`;
- the inspected `Do` routine performs stateful integer arithmetic and returns a 32-bit value;
- it does not itself issue a USB request;
- its caller chain and exact purpose remain untraced.

Accordingly, the five apparent stage values (0–4) must not be treated as five USB boot stages. Mapping that property path may still be useful later, but it is not the current boot-sequence critical path. This corrects the emphasis in the 15 December boot-priority note.

Source record: `docs/session-record-2026-11-25-initHardware-analysis.md`, section “Separate LatencyProfiler investigation”.

## Actual confirmed original startup path

The static Mavericks `initHardware()` call flow is:

1. `UsbSetConfiguration(1, false)` at `0x5118`;
2. obtain/read the USB-related object's `bcdDevice` property;
3. `UsbRematchInterface(0)` at `0x51b2`;
4. conditionally `UsbRematchInterface(6)`;
5. call `FirmwareHandshake(false)` at `0x4fc6`;
6. on the permitted path, call `RayDevice::CreateAudioEngines()` at `0xc9ca`.

This is the confirmed static call order, not proof that each operation succeeds on modern macOS or that the handshake's return means firmware acceptance. The one-byte handshake's response `0x01` is a retry condition.

## Immediate reverse-engineering target: UsbSetConfiguration provider path

The most direct unresolved operation on the actual startup path is `UsbSetConfiguration(unsigned char, bool)` at `0x5118`.

The existing disassembly notes record that this wrapper coordinates provider virtual calls at byte offsets:

- `+0x5d0` — preparation step;
- `+0x8c0` — called with requested configuration byte and Boolean argument;
- `+0x5e0` — subsequent state inspection;
- `+0x5d8` — conditionally called with argument zero.

These are offsets in the relevant provider/interface object's vtable as observed in the original binary. Their concrete method identities and side effects are not yet resolved. Do not translate them directly into modern USB API calls by guesswork.

### Static-only tasks

1. Recover the complete instruction window for `UsbSetConfiguration` (`0x5118`) and annotate every branch, register argument, return value and object pointer.
2. Identify the concrete dynamic object used for each virtual call. Trace the object acquisition path and its class/vtable, not just the slot offsets.
3. Resolve the targets behind `+0x5d0`, `+0x8c0`, `+0x5e0`, and `+0x5d8` using the correct Itanium ABI address point.
4. Determine whether the `+0x8c0` operation is a configuration request, a wrapper around an IOKit interface operation, or another coordinated service action. Require the target implementation and call arguments as evidence.
5. Trace all callers of `UsbSetConfiguration`, `UsbResetDevice` (`0x526e`), and `UsbReEnumerateDevice` (`0x5290`). Establish whether reset or re-enumeration is reachable from ordinary startup, an error path, power management, or teardown.
6. Continue into `UsbRematchInterface` at `0x51b2` and resolve its provider calls, especially iterator acquisition `+0x898`, interface-number query `+0x8b0`, and matched-object operation `+0x5b0`.
7. Only after the above, trace the concrete `RayDevice::CreateAudioEngines()` implementation far enough to identify the first actual device-ready condition and whether it performs additional hardware setup.

### Required evidence format

For every resolved call, record:

- caller address and instruction address;
- concrete receiver/object type and how it is established;
- vtable symbol and ABI address point;
- slot byte offset and resolved target address/symbol;
- argument values/registers at the call site;
- return-value tests and branch destinations;
- any USB request fields, payload, delay or retry behaviour only where the target body proves them;
- confidence level and remaining ambiguity.

Keep the raw proprietary binary and full disassembly private. Public GitHub notes may contain concise conclusions and minimal non-infringing factual metadata, not copied disassembly or binary data.

## Safe extraction on the private Mavericks reference

When the reference Mac is available, collect only the narrow static material needed. These commands inspect the existing file and do not load the kext, attach to the Mbox, or send USB traffic:

```sh
BIN="/System/Library/Extensions/DigidesignMbox2.kext/Contents/MacOS/DigidesignMbox2"

echo "===== BINARY IDENTITY ====="
shasum -a 256 "$BIN"
file "$BIN"
otool -arch x86_64 -l "$BIN" | head -80

echo "===== SYMBOLS OF INTEREST ====="
nm -nm "$BIN" | c++filt | grep -E 'UsbSetConfiguration|UsbRematchInterface|UsbResetDevice|UsbReEnumerateDevice|CreateAudioEngines|initHardware|FirmwareHandshake'

echo "===== NARROW DISASSEMBLY: CONFIGURATION WRAPPER ====="
otool -arch x86_64 -tvV "$BIN" | awk '
  /^0000000000005118[[:space:]]/ {show=1}
  show {print}
  show && /^00000000000051b2[[:space:]]/ {exit}
'

echo "===== NARROW DISASSEMBLY: REMATCH AND LIFECYCLE HELPERS ====="
otool -arch x86_64 -tvV "$BIN" | awk '
  /^00000000000051b2[[:space:]]/ {show=1}
  show {print}
  show && /^0000000000005290[[:space:]]/ {exit}
'
```

The awk boundaries are collection conveniences, not a substitute for checking exact function boundaries in the symbol table. If the local `otool` format differs, retain the full text output privately and extract by address without editing instructions.

## Hardware safety boundary

This investigation is static-only. It does not authorise:

- another `0xc0/0x85` control request;
- SET_CONFIGURATION or interface/alternate-setting changes;
- USB reset or re-enumeration;
- stopping `usbaudiod`, claiming/seizing interfaces, or changing SIP/security;
- any live test intended to provoke an LED change.

The previous modern-macOS polling attempt ended with `kIOReturnNoDevice` and a changed USB session identity. Before any new live request, first establish the static operation and its modern equivalent, review the session-identity evidence, specify one bounded test with exact request fields and stop conditions, and obtain explicit user approval.

## Completion gate

The boot investigation is ready to move from static analysis to implementation planning only when the configuration/rematch call graph, lifecycle/error paths, firmware polling semantics, and concrete engine-creation entry conditions are documented without conflating the `LatencyProfiler` property mechanism with USB startup.


## Status update — investigation targets superseded

The provider calls inside `UsbRematchInterface()` were already resolved by the 7 December Mavericks vtable analysis: `FindNextInterface`, `GetInterfaceNumber`, and synchronous `registerService(2)`. The `RayEngine::initHardware()` `+0xcf0` target is now proven by vtable bytes to be `CreateAudioInterfaceServices()`. The first device-changing engine stage is now mapped through alternate-setting selection and endpoint sample-rate `SET_CUR`; see `research/first-hardware-configuration-altsetting-and-samplerate-2026-12-15.md`. The current default standard-Mbox-2 alternate is 3 (Internal clock), not Linux alt 2. The next work is full alternate-info/endpoint mapping and identifying any LED-related operation. `DigiHandshake::Do` remains a separate `LatencyProfiler` property path, not a confirmed boot stage.
