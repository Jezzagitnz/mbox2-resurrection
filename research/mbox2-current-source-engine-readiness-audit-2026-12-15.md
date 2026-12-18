# Mbox 2 current-source audit — engine readiness and unresolved topology

**Date:** 15 December 2026  
**Branch reviewed:** `mbox2-matt-integration` (code inherited from `userspace-foundation`)  
**Purpose:** Record what the current source tree actually implements, identify contradictions that must be resolved before engine integration, and define the safe next coding boundary.

## 1. Executive result

The current repository contains useful USB discovery/diagnostic code, protocol constants/tests, and small Swift models for stream topology/lifecycle/buffer ownership. It does **not yet contain a functioning Mbox user-space audio engine, an isochronous transfer scheduler, a shared-memory audio ring, or a Core Audio AudioServerPlugIn target**.

This is a source inspection, not a build or runtime test. No files in the existing implementation were changed by this review.

## 2. Concrete source findings

### 2.1 Interface lists disagree

`Mbox2Control/Services/Mbox2USBService.swift` currently sets:

```swift
private let audioInterfaceNumbers: [UInt16] = [2, 4, 5]
```

The same branch's `Mbox2Control/Models/Mbox2AudioStreamTopology.swift` maps:

- interface 2 → logical stream 0, playback
- interface 3 → logical stream 0, playback
- interface 4 → logical stream 1, capture
- interface 5 → logical stream 1, capture

So the diagnostic service attempts to open 2, 4 and 5, while the model claims 2, 3, 4 and 5. Interface 3 is omitted from the open list. The Linux Mbox quirk independently identifies interface 2 as playback and interface 4 as capture, and ignores 3 and 5.

**Decision:** do not simply change the array to either `[2,4]` or `[2,3,4,5]` yet. The original Mavericks driver's four records and factory/selector call sites must be decoded first. The Linux quirk is strong corroboration for its own two-stream setup, not proof of the proprietary driver's four-service design.

### 2.2 Current USB service opens interfaces but has no audio streaming implementation

The service has ordinary device/interface open and close wrappers, interface 6 pipe inspection, and synchronous bulk IN/OUT diagnostic helpers. The reviewed file contains no `ReadIsochPipeAsync`, `WriteIsochPipeAsync`, `ReadPipe` audio stream path, or `SetAlternateInterface` call.

This means its successful interface open result must not be described as audio initialisation or audio I/O. In particular:
- interface 6 is the separate MIDI interface, not the audio stream;
- bulk helpers on interface 6 are diagnostic operations, not the audio transport;
- the existing service does not yet schedule any isochronous audio transfers.

The service uses ordinary `USBDeviceOpen` / `USBInterfaceOpen` wrappers. The reviewed source contains no `USBDeviceOpenSeize` call. Keep it that way.

### 2.3 Existing buffer pool is a lifecycle model, not a real-time ring

`Mbox2Control/Models/Mbox2AudioBufferPool.swift` is a Swift value type containing an array of slots and ownership states. It is useful as a simple state-machine/test model, but it is not suitable as the actual bridge transport:
- no shared-memory mapping or cross-process ABI;
- no atomic producer/consumer indices or memory ordering;
- mutating array operations and linear searches are not real-time callback primitives;
- no absolute sample-time playback addressing;
- no fixed-size interleaved PCM storage.

Do not extend this Swift model into the HAL audio callback. Keep it as a diagnostic/model type or replace it later with tests around the real C-compatible ring contract.

### 2.4 Existing stream lifecycle model is intentionally small

`Mbox2AudioStreamLifecycle.swift` represents allowed state transitions and maps direction to a buffer route. It contains no USB request ownership, asynchronous callback lifetime, in-flight accounting, drain/restart, or error recovery. It can inform the higher-level state machine but is not an engine lifecycle implementation.

### 2.5 Protocol header preserves an important distinction

`protocol/include/mbox2/protocol.hpp` separately represents:
- Mavericks one-byte handshake: `C0/85`, `wValue=1` for false, `wIndex=1`, `wLength=1`, accepted byte `0x01`;
- Linux boot-status poll: `C0/85`, `wValue=1`, `wIndex=0`, `wLength=18`.

This separation is correct and should be preserved. The Linux three-byte magic initialisation sequence is not yet represented as a typed protocol record in this header; it should not be added as executable code until the control-transfer evidence and hardware-safety review are complete.

One small semantic caution: the header calls the retry constant `MaximumRetries = 30`, while the Swift diagnostic loop uses up to 31 total attempts. Preserve the distinction between retry count and total attempt count in future API names/tests; don't silently treat them as equivalent.

### 2.6 Matt's scheduler is a reference design, not a drop-in implementation

Current Matt bridge source uses:
- a pool of 32 in-flight isochronous requests per direction;
- 16 frame-list entries per request;
- high-speed USB microframe scheduling (125 µs cadence);
- device-specific 8-channel capture / 6-channel playback payload layout.

Mbox 2 is full-speed USB with 1 ms frames. The request pool/callback ownership/recovery concepts are reusable, but packet cadence, scheduling horizon, endpoint geometry, frame packing and sample conversion must be rebuilt for the Mbox descriptors and original-driver evidence. Do not copy Matt's numeric constants, endpoint/interface numbers, channel maps, or audio unpacking.

Matt's ring demonstrates useful design patterns (capture SPSC FIFO, time-addressed playback, independent hardware frame clock), but its 8/6 channel layout and structure are Eleven Rack-specific. A separate versioned Mbox ABI is required.

## 3. Current implementation status (accurate wording)

| Area | Current status |
|---|---|
| USB device discovery | Implemented / previously exercised |
| Interface 6 ordinary open | Implemented / previously exercised |
| Audio interface open diagnostics | Implemented, but candidate list conflicts with topology model |
| Firmware handshake diagnostic | Implemented as manual-only probe; not a verified startup path |
| Interface alternate-setting selection | Not implemented in reviewed service |
| Audio isochronous IN/OUT | Not implemented in reviewed service |
| Async request pool and recovery | Not implemented for Mbox |
| Mbox shared-memory transport | Not implemented |
| Mbox HAL AudioServerPlugIn | No target/source found in the reviewed repository root |
| LUNA validation | Not reached |

Do not reopen completed enumeration or Audio MIDI Setup milestones. This table is about the later audio-engine work.

## 4. Safe next implementation boundary

While the original binary is being analysed, useful coding can proceed without guessing USB protocol details:

1. Specify a versioned C-compatible Mbox ring ABI with fixed-width fields, explicit alignment and compile-time size/offset assertions.
2. Add platform-independent ring unit tests for wraparound, overrun/underrun, generation changes, and playback writes at overlapping/nonsequential sample times.
3. Define an engine/HAL control contract (start, stop, sample-rate request, status, counters) without implementing device control requests.
4. Define an isoch request abstraction whose cadence, frame count and packet capacity are injected from a validated endpoint profile; no Eleven Rack constants.
5. Keep actual USB open/alternate-setting/startup sequencing gated on original-driver disassembly and explicit hardware review.

The ring contract can be prepared independently, but do not claim it is a working Core Audio transport until the HAL target and process-shared mapping exist.

## 5. Explicit non-actions

- No source code was copied from Matt's repository in this audit.
- No USB hardware was accessed and no control request was sent.
- No audio interfaces were opened by this review.
- No Mbox implementation source was modified.
- No build or macOS test was run.
- No SIP, Startup Security, DriverKit or seize path is proposed.


## 17 December 2026 correction — interface list is mode-dependent, not a default-path contradiction

The 15 December section 2.1 correctly recorded that the USB diagnostic service lists interfaces `[2, 4, 5]`, while the topology model contains assignments for interfaces 2–5. Subsequent exact analysis of the original Mavericks driver's `kStreamInterface` table and `RayPrefData::IsInterfaceEnabled()` resolves the apparent discrepancy:

| Interface | Original role | Standard default (Internal, AC3 off) |
|---:|---|---|
| 2 | Playback, type 0 | Enabled |
| 3 | Alternate playback path, type 1 | Disabled |
| 4 | Capture, type 3 | Enabled |
| 5 | Capture, type 2 | Enabled |

The original preference logic enables interfaces 2, 4 and 5 when AC3 output is off (mask `0x34`). When AC3 output is on, it enables only interface 3. The standard Mbox 2 initial preference bytes are zero, so the default active set is 2, 4 and 5. The existing diagnostic service's `[2, 4, 5]` list therefore matches the default active set; the topology model's four assignments represent the driver's full set of possible stream-interface records, not four simultaneously active default interfaces.

This is a **documentation/model-semantics gap**, not evidence that the diagnostic list should be expanded. Do not change the service list to include interface 3. The AC3 path's requested alternate setting 6 is not resolvable through the original driver's 12-record `kAltInfo` table and remains unsupported/unimplemented.

Linux's fixed stereo quirk (playback interface 2 and capture interface 4) is a separate configuration and must not be treated as the proprietary driver's complete default topology.

Primary project evidence:
- `research/standard-mbox2-default-altsetting-and-interface-selection-2026-12-15.md`
- `research/sample-rate-clock-control.md`
- `protocol/include/mbox2/engine_boot_sequence.hpp`

No source code or USB behaviour was changed by this correction.
