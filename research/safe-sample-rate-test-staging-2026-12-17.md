# Safe Mbox 2 sample-rate test staging — 17 December 2026

## Purpose

Prepare a test sequence around the original driver's endpoint sample-rate request without sending an unreviewed command to the connected Mbox 2. This is a test plan and offline test implementation, not authorisation to perform live USB writes.

## Static facts used by the offline model

For the standard Mbox 2 default mode (Internal clock, AC3 off, interfaces 2/4/5 at alternate setting 3), the original driver sends sample-rate SET_CUR to the three active data endpoints:

- Interface 2 OUT data endpoint `0x03`.
- Interface 4 IN data endpoint `0x85`.
- Interface 5 IN data endpoint `0x86`.

Feedback endpoint `0x83` is not a SET_CUR target.

The original request fields are `bmRequestType=0x22`, `bRequest=0x01`, `wValue=0x0100`, `wIndex=endpoint address`, and `wLength=3`. The three-byte integer-Hz payloads are little-endian: 44.1 kHz is `44 AC 00`; 48 kHz is `80 BB 00`.

These are static reverse-engineering findings. They do not prove a live request will be accepted or harmless on modern macOS.

## Test stages

### Stage 0 — offline protocol tests (implemented)

Files:

- `tools/mbox2_sample_rate_request.py`
- `tools/tests/test_mbox2_sample_rate_request.py`

The tests verify:

- the exact three-byte payloads for 44.1 and 48 kHz;
- the request type, request code, value and length;
- the three default data endpoint targets;
- rejection of feedback endpoint `0x83`, unknown endpoints and unsupported rates.

This is ordinary host-side code only. It constructs request metadata and byte arrays; it has no USB imports and cannot send a request.

### Stage 1 — passive live inventory (existing)

Use the existing hardware-readiness candidate to record:

- current `UsbExclusiveOwner` values for interfaces 2, 4, 5 and 6;
- Core Audio device identity, streams, channels, formats and rates;
- the existing ordinary device-level open/close result as a separate observation.

The probe must not open interfaces 2/4/5. If any required interface is owned by `usbaudiod`, stop the direct-interface path. Missing owner properties are not proof that an interface is available.

The device-level open/close check is not a USB transfer and does not grant audio-interface access. A failure is recorded once; no seize, elevated retry, reset or service manipulation follows.

### Stage 2 — read-only endpoint rate query (not implemented)

The original binary contains a three-byte endpoint GET_CUR request (`bmRequestType=0xA2`, `bRequest=0x81`, `wValue=0x0100`, `wIndex=endpoint address`, `wLength=3`). Do not add or run a live query until the device-level request API, request recipient semantics, ownership interaction and cleanup behaviour have been reviewed against the current macOS SDK and the target Mac.

Even a GET_CUR is a live USB transaction. It is not part of the current safe candidate.

### Stage 3 — endpoint SET_CUR (not implemented; separate approval required)

Do not send the SET_CUR request merely because the payload is now known. Before any write, require:

1. A fresh Stage 1 report and explicit confirmation that no required interface is being opened or seized.
2. A documented, reviewed device-control request path and its exact IOUSB return/error behaviour.
3. A clear reason to issue a sample-rate change, plus confirmation of the active configuration and endpoint descriptor context.
4. A bounded plan for one endpoint at a time, expected response, failure handling and stop conditions.
5. Explicit user approval for the specific live write.

Do not send the request to feedback endpoint `0x83`. Do not change alternate settings, configuration, firmware, EEPROM, or reset/re-enumerate the device as part of this test.

## Running the current tests

From the Mbox 2 repository root on the M1 Pro:

```sh
bash tools/build-mbox2-hardware-candidate.sh --build-only
```

This compiles the diagnostics, runs offline capability tests and the new offline sample-rate request tests, and compile-checks IOUSBHost API declarations. It does not query or operate connected hardware.

For the separately staged live inventory, omit `--build-only` only when the Mac is available and the user has chosen to run the existing bounded diagnostic. That mode reads registry/Core Audio state and performs one ordinary device-level open/close; it still sends no USB request and opens no interface.

## Current boundary

Implemented: offline request encoding tests and the existing read-only inventory candidate.

Not implemented or authorised: live GET_CUR, live SET_CUR, interface opens, alternate-setting changes, IOProc start, streaming, device reset, firmware/EEPROM operations, seizure/capture, or system-service changes.

No claim is made that these tests initialise the device, change its LEDs, or establish audio I/O.
