# Mbox 2 source and transfer architecture review — 15 December 2026

## Purpose

This review consolidates the current Mbox source state against the recorded original-driver findings, Linux device-specific quirk evidence, and Matt Housley's Eleven Rack implementation. It identifies what can be safely implemented now and what must remain unresolved until the original binary tables and real Mbox descriptors are reconciled.

This is a source review, not a claim that the code builds or that USB streaming has been tested.

## 1. Current Mbox source findings

### 1.1 Audio-interface enumeration inconsistency

The current source contains two incompatible descriptions of the four interface numbers:

- `Mbox2AudioStreamTopology.swift` assigns:
  - interface 2 -> logical stream 0, playback;
  - interface 3 -> logical stream 0, playback;
  - interface 4 -> logical stream 1, capture;
  - interface 5 -> logical stream 1, capture.
- `Mbox2USBService.swift` currently attempts to open only `[2, 4, 5]`.

This is a confirmed source inconsistency. It is not yet proof that either list is the correct operational audio topology.

The Linux Mbox 2 quirk's active stream profile is materially narrower:

- interface 2, alternate setting 2, isochronous OUT endpoint `0x03`, playback;
- interface 4, alternate setting 2, isochronous IN endpoint `0x85`, capture;
- interfaces 3 and 5 are not used by that Linux quirk.

The original Mavericks driver's stream table has four records for interfaces 2–5. The existence of a record does not prove that all four interfaces must be opened concurrently, nor that interfaces 2/3 are a stereo pair and 4/5 a capture pair. The original driver also maps selectors 3–6 to AdaptiveRead, AdaptiveWrite, AsyncRead and AsyncWrite; selector call sites must be traced before assigning those classes to a particular interface.

**Decision:** do not silently change the service list to four interfaces, and do not treat the current topology assignments as confirmed. The interface-to-direction mapping remains provisional until the original table fields, factory selector call sites, and Mbox configuration descriptors agree.

### 1.2 Existing USB service is discovery/open/diagnostic scaffolding

The reviewed `Mbox2USBService.swift` currently:

- discovers the device by VID/PID;
- uses ordinary `USBInterfaceOpen` for interface objects;
- has no seize fallback in the reviewed open path;
- contains a manual, non-automatic device-level Mavericks handshake probe/poller;
- contains generic bulk-pipe helpers associated with the currently opened interface 6;
- attempts audio-interface opens but does not yet implement an isochronous audio scheduler.

Interface 6 must remain distinct from the audio transport. Its endpoints are MIDI/control transport, not evidence that audio packets should be sent through those pipes.

The existing manual handshake functions are potentially hardware-changing diagnostics. They must remain opt-in and must not be invoked by automatic startup. This research task did not execute them.

### 1.3 Existing topology/lifecycle/buffer models are not an audio engine

The Swift topology, lifecycle and buffer-pool models currently express logical assignments and simple ownership transitions. They do not implement:

- USB isochronous request submission/completion;
- per-frame packet status inspection;
- request-pool ownership across asynchronous callbacks;
- full-speed bus-frame scheduling;
- stream drain/abort ordering;
- capture/playback sample conversion;
- Core Audio shared-memory transport.

They are useful scaffolding, but should not be represented as proof of real-time audio I/O.

## 2. What can be transferred from Matt's Eleven Rack architecture

The reviewed Matt engine source establishes several reusable structural patterns:

1. Separate device-level and interface-level USB objects.
2. Ordinary device open followed by separate ordinary streaming-interface opens.
3. Discover isochronous pipes by endpoint direction and transfer type rather than assuming pipe reference numbers.
4. Maintain explicit request structures and pools for asynchronous IN and OUT transfers.
5. Keep the USB completion path responsible for accounting and re-arming, with clear request ownership.
6. Inspect per-frame actual counts/status, not only the aggregate completion result.
7. Stop submissions, abort/drain in-flight requests, and only then change alternate settings or close interfaces.
8. Keep Core Audio HAL callbacks independent of USB calls, blocking attachment, and logging.
9. Use a shared-memory ring to bridge the user-space USB engine and AudioServerPlugIn.
10. Use time-addressed playback rather than a simple FIFO assumption when multiple Core Audio clients can write at different times.

### 2.1 What must not be copied

Matt's Eleven Rack is USB high-speed. Its reviewed engine uses:

- 125 microsecond microframes;
- eight microframes per 1 ms USB frame;
- frame-list scheduling constants based on high-speed operation;
- endpoint packet sizing and channel formats specific to Eleven Rack;
- a device-specific sample-rate and clock sequence.

Mbox 2 is USB full-speed, with 1 ms frames. The high-speed frame-list arithmetic and constants must not be copied. The Eleven Rack's channel counts, 32-bit lane layout, endpoint addresses, sample rates and rate-follow protocol are also device-specific.

Matt's current engine includes `USBDeviceOpenSeize` fallback and device reset/re-enumeration recovery paths. These are excluded from Mbox 2. Mbox 2 must use ordinary opens only; if ordinary access is denied, fail clearly and stop. No seize, reset, re-enumeration or forced capture fallback is permitted.

## 3. Mbox 2 transfer design constraints

The eventual Mbox engine should be split into independently reviewable layers:

### A. Device/protocol layer

- Match only VID `0x0DBA`, PID `0x3000`.
- Preserve configuration and interface ownership boundaries.
- Keep the Mavericks one-byte handshake distinct from Linux's 18-byte boot-status request.
- Do not issue a vendor request automatically until the handshake state machine and safe ownership rules are validated against original-driver evidence.

### B. Interface/endpoint layer

- Enumerate descriptor-derived interface/alternate-setting/endpoint information.
- Open only the interface numbers and alternates justified by original-driver evidence.
- Discover pipe references from endpoint descriptors/properties; do not hard-code pipe indices.
- Require ordinary interface opens; no seize fallback.
- Do not set an alternate setting until the relevant interface is ordinarily opened and the selected alternate is verified to exist.

### C. Full-speed isochronous scheduler

- Treat each full-speed USB frame as 1 ms; do not use high-speed microframe timing.
- Calculate packet sizes from the Mbox endpoint descriptors and the selected sample rate/format.
- Use bounded pools of in-flight requests with explicit ownership states.
- Account for each frame's status and actual byte count.
- Handle transient request errors without leaking request objects or silently dropping submissions.
- On shutdown or reconfiguration: stop new submissions, abort outstanding requests, wait for bounded drain completion, then return interfaces to alternate zero and close.
- Keep callbacks bounded and avoid blocking locks, file I/O and logging on real-time paths.

The exact packet cadence, feedback behaviour, transfer class and data layout remain open until the original driver and Mbox descriptors are reconciled.

### D. Core Audio transport

- Keep the AudioServerPlugIn HAL independent from USB scheduling.
- Attach/map shared memory outside the real-time IO callback.
- Use lock-free or carefully bounded single-producer/single-consumer ring operations with explicit frame counters.
- Preserve time-addressed playback semantics where multiple clients may contribute to a shared device.
- Define restart, underrun, overrun and discontinuity behaviour before enabling audio IO.

### E. UI/control boundary

Retain the existing Mbox application UI and diagnostics. The UI should communicate with the engine through a defined control/status interface. It should not own USB interface objects or perform USB streaming itself.

## 4. Original-driver table analysis — immediate next tasks

The following addresses are recorded in the existing offline analysis plan and must be checked against the verified original binary:

| Item | Address / offset | Required result |
|---|---:|---|
| Stream-interface table | `0x1dab0` | Decode all four 12-byte records by tracing every field read |
| Stream-interface count | `0x1dae0` | Verify count and cross-references |
| Alternate-setting table | `0x1db30` | Dump 12 records, 28-byte stride |
| Alternate lookup | `0x7dc4` | Identify lookup key and copied fields |
| Interface factory | `0x45b2` | Trace selector 3–6 callers and returned concrete classes |
| Interface rematch | `0x51b2` | Verify use in startup and stream lifecycle |
| Audio-engine creation | `0xc9ca` | Trace stream-to-interface construction |

For each field, record: source address, instruction range, width, consumers, inferred meaning, and confidence. Do not infer semantics solely from a class name or table adjacency.

The recorded stream table bytes are:

| Interface | Bytes |
|---:|---|
| 2 | `02 00 00 00 00 00 00 00 00 00 00 00` |
| 3 | `03 00 00 00 00 00 00 00 01 00 00 00` |
| 4 | `04 00 00 00 01 00 00 00 03 00 00 00` |
| 5 | `05 00 00 00 01 00 00 00 02 00 00 00` |

The apparent variation in the final two 32-bit fields is not self-explanatory. Trace reads and consumers before labelling them.

## 5. Evidence and confidence ledger

| Claim | Current evidence | Confidence / status |
|---|---|---|
| Mbox identity is VID/PID `0x0DBA:0x3000` | Device observations and current source | High |
| Interface 6 is separate from audio streaming | Existing device observations and service separation | High |
| Linux uses interface 2 alt 2 / EP `0x03` OUT for playback | Linux device quirk | High for Linux implementation; not yet original-driver proof |
| Linux uses interface 4 alt 2 / EP `0x85` IN for capture | Linux device quirk | High for Linux implementation; not yet original-driver proof |
| Original driver has records for interfaces 2–5 | Recorded original-driver table | High, pending revalidation against acquired binary |
| All four interfaces are simultaneously required | Not established | Open |
| Interfaces 2/3 are both playback and 4/5 both capture | Current Swift topology guess only | Unverified |
| Mbox USB audio is 4-channel capture simultaneously | Physical connectors only; Linux quirk is stereo | Not established |
| Capture source selection is analogue vs S/PDIF | Not yet traced | Open |
| Mbox packet cadence/feedback/transfer class | Original transfer call sites and descriptor correlation outstanding | Open |

## 6. Safe implementation order

1. Complete original-driver table and selector-call-site analysis.
2. Capture/read the real Mbox configuration descriptors without changing device state.
3. Reconcile original-driver, Linux and descriptor evidence into one explicit interface/alternate/endpoint map.
4. Add pure unit-tested packet-size and full-speed frame-cadence calculations from confirmed descriptor/format inputs.
5. Implement request ownership and teardown state machines as hardware-independent code with tests.
6. Implement the ordinary-open IOUSBLib streaming layer.
7. Implement the HAL/shared-memory bridge.
8. Validate two-way Core Audio audio before attempting LUNA.

No device streaming, reset, seize, SIP changes, DriverKit, or automatic vendor control requests are part of steps 1–5.

## 7. Validation status

- Source review performed against the current GitHub integration branch and Matt's public source.
- No local macOS compilation was performed.
- No Python test execution was performed in this review.
- No USB hardware was accessed.
- No original proprietary binary or disassembly dump was added to the public repository.
