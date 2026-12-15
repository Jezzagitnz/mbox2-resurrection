# DigiHandshake disassembly: LatencyProfiler is not the USB boot handshake

**Target:** Original full-size Digidesign Mbox 2 driver, Mavericks 10.9.5 x86_64  
**Binary:** 10.3.9f4 / 10.3.9.12; SHA-256 `7dd2fb0d19b80aa3615aa72866c00a98345fbc6e3e375e70d9cbca6411539f9d`  
**Analysis type:** Static disassembly of the existing binary. No hardware operations.

## Finding

The separately named `DigiHandshake::Do(int)` routine at `0x9f66` is not evidence of a USB firmware-startup exchange. The property handler at `0x9f00` is specifically keyed to the string `LatencyProfiler`; it parses an optional decimal suffix, calls `DigiHandshake::Do(int)`, and wraps the returned integer in a 32-bit `OSNumber`.

The inspected `Do` body and its four separately named helpers contain integer arithmetic and updates to static state variables (`sStage`, `s1`, `s2`, `s3`). They do not construct a USB control request, call the USB provider's request method, access the device/provider object, or invoke an interface/endpoint operation. The stage-dispatch logic is therefore a property-value calculation/state machine, not a device boot protocol.

## Handler behaviour

At `0x9f00`, the handler:

1. Compares the supplied property name prefix against `LatencyProfiler`.
2. If the name has a suffix, parses it using `strtol(..., 10)`.
3. Passes the parsed integer to `DigiHandshake::Do(int)`.
4. Converts the returned integer to an `OSNumber` with a 32-bit width.
5. With no suffix, supplies zero to the number-construction path.

The call to `Do` is thus driven by a property-name/value query path. It is not called from the confirmed `initHardware()` sequence in the inspected call flow.

## Do() structure

At `0x9f66`, `Do(int)` checks the input. A zero input takes a reset/initialisation branch that writes the static state fields. A non-zero input dispatches on the static `sStage` value, with a bounds check against 4 and a five-entry jump-table shape for states 0–4. The state handlers perform integer multiply, shift, divide/remainder-style constant arithmetic, comparisons and assignments to `s1`, `s2`, and `s3`.

The separate helper symbols are:

| Helper | Address | Signature from symbol |
|---|---:|---|
| `Stage1` | `0xa174` | `Stage1(int, int*, int*)` |
| `Stage4` | `0xa1a8` | `Stage4(int, int)` |
| `Stage2` | `0xa1da` | `Stage2(int)` |
| `Stage3` | `0xa1e6` | `Stage3(int, int, int*)` |

The helper bodies are arithmetic-only. Their names describe internal stages of this calculation; they must not be mistaken for four additional USB boot stages.

## Relationship to the actual Mbox 2 startup path

Keep these mechanisms separate:

- **Actual device startup:** `initHardware()` performs USB configuration, interface rematching, then `FirmwareHandshake(false)`, and on the successful path creates audio engines.
- **Firmware polling:** `FirmwareHandshake(bool)` submits the distinct one-byte vendor control request `0xC0/0x85`, with `wIndex=1` and `wLength=1`.
- **LatencyProfiler calculation:** `HandleDigiHandshakeProperty` parses a property suffix and returns a 32-bit numeric value calculated by `DigiHandshake::Do`.

The earlier working note's phrase “separate multi-stage handshake” was too suggestive of a second hardware protocol. This analysis narrows that description: it is a multi-stage arithmetic/property calculation. No evidence currently connects it to firmware readiness, USB ownership, LED state, audio-engine creation, or stream start.

## Evidence limits and next step

This conclusion is based on the disassembly window for the property handler, `DigiHandshake::Do`, and the four named helper functions, plus their symbol names. It does not establish the user-visible meaning of the LatencyProfiler number or who queries the property at runtime.

The next useful boot-sequence target is back on the confirmed path: resolve the provider virtual methods called by `UsbSetConfiguration()` and `UsbRematchInterface()`, then trace their callers and any reset/re-enumeration path. Do not replay any of those operations on hardware without a separately reviewed proposal and explicit approval.

## Source provenance

Private analysis record of the original Mavericks driver binary. Public repository contains this paraphrased technical finding only; no proprietary binary or raw disassembly is included.
