# Mbox 2 engine/HAL lifecycle and control contract — draft

Status: design-only contract. This document defines process responsibilities and a candidate shared control mailbox. It does not implement USB requests, Core Audio calls, shared-memory mapping, or device startup.

## Process boundary

- **HAL plug-in:** owns Core Audio device/stream properties and real-time I/O callbacks. It reads capture frames and writes time-addressed playback frames. It never opens USB, changes USB alternate settings, sends device control requests, waits for the engine, allocates, logs, or performs blocking IPC in an I/O callback.
- **User-space engine:** sole owner of ordinary USB device/interface handles, device initialisation, isochronous scheduling, hardware sample clock, sample conversion and transport lifecycle.
- **Control client:** a non-real-time HAL/control-plane thread submits start, stop and format requests. It must not issue synchronous waits from an I/O callback.
- **Shared transport:** carries audio and clock data. The separate control mailbox carries lifecycle requests and status; audio ring occupancy is never used as device clock or lifecycle state.

## Lifecycle state model

States:
- STOPPED: no audio transfers are scheduled; transport generation is quiesced.
- STARTING: engine validates current configuration, prepares transfer resources and establishes device stream state.
- RUNNING: audio transport is active and the engine advances the hardware sample-time clock.
- STOPPING: engine stops scheduling new transfers, drains/completes in-flight requests, then invalidates the active generation.
- FAULTED: engine has stopped audio scheduling after an unrecoverable error; diagnostic status remains readable. A new start requires an explicit recovery decision, not an automatic USB reset/re-enumeration.

Allowed transitions:
- STOPPED -> STARTING on an accepted start request.
- STARTING -> RUNNING only after every startup prerequisite succeeds.
- STARTING -> STOPPED on a clean, recoverable startup failure.
- STARTING -> FAULTED when cleanup cannot establish a known-safe stopped state.
- RUNNING -> STOPPING on stop or a controlled format change.
- STOPPING -> STOPPED after in-flight work is drained and the generation is invalidated.
- STOPPING -> FAULTED if drain/cleanup fails.
- FAULTED -> STOPPING only through an explicit recovery request/policy; no implicit retry loop.
- FAULTED -> STOPPED only after resources are confirmed quiescent.

The HAL must not report a running device merely because a start command was queued. It reports running only after observing an engine status snapshot in RUNNING for the current generation.

## Candidate single-outstanding-command mailbox

Use a separate, fixed-width control structure rather than adding control fields to the v1 audio header. This avoids changing the audio ABI layout while lifecycle semantics are still being reviewed.

One command may be outstanding at a time:
1. HAL control thread checks command_sequence == command_acknowledged_sequence.
2. It fills the command payload (opcode, request ID, requested sample rate and optional channel preferences) then publishes the new sequence with release ordering.
3. Engine observes the sequence with acquire ordering, copies the immutable payload, validates it, and performs work on its non-real-time control thread.
4. Engine publishes result and acknowledgement sequence only after it has accepted/rejected/completed the request according to the opcode's documented completion point.
5. HAL may submit the next command only after the acknowledgement matches the submitted sequence.

The command payload remains immutable until acknowledgement. The producer must reject/queue locally rather than overwrite an unacknowledged command. Sequence zero means no command has ever been published. Sequence wrap is treated as a protocol reset requiring both sides to quiesce.

## Status snapshot

Engine publishes a separate status snapshot containing:
- status sequence (seqlock-style publication marker);
- lifecycle state and last result/error;
- current transport generation;
- active sample rate and active capture/playback channel counts;
- hardware sample-time position;
- completed command/request ID;
- diagnostic counters (USB transfer errors, resubmissions, in-flight request count, underruns/overruns and recovery count).

Status readers retry a bounded number of times if a snapshot is being updated. A failed snapshot read returns the last known status; it must never spin indefinitely in a real-time callback. Prefer reading status on a non-real-time property/control path. All fields shared concurrently must be atomic or protected by a documented sequence protocol whose C/C++ memory model is verified; plain racy reads are not acceptable.

## Command semantics

- START: asks the engine to initialise the already-authorised device path and start streams. Completion is reported only after the engine reaches RUNNING or a defined failure state.
- STOP: asks the engine to stop scheduling and drain in-flight work. Completion is reported only after a known-safe stopped/faulted state is reached.
- SET_SAMPLE_RATE: asks for a supported rate change. The engine performs a controlled stop/change/restart sequence and increments generation only after both sides are quiesced. The currently evidenced legacy rates are 44.1 and 48 kHz, but support must be confirmed against the modern device path before being advertised.
- Unknown opcodes, unsupported rates, invalid channel requests, stale generations and busy mailbox submissions return explicit errors; they do not trigger USB reset, re-enumeration, interface seizure, or a fallback capture path.

## Real-time and safety invariants

- No synchronous command waits from per-cycle real-time callbacks (DoIOOperation, BeginIOOperation or EndIOOperation). StartIO/StopIO are lifecycle callbacks and may coordinate bounded engine startup/shutdown as described below.
- No USB operation, device open/close, alternate-setting change, allocation, lock, logging or blocking IPC in an I/O callback.
- All start/stop/rate changes run on the engine's non-real-time control path.
- Stop drains in-flight requests before freeing transfer buffers or changing generation.
- Every transfer callback validates the active generation before publishing data.
- A fault stops new scheduling and preserves enough status for diagnosis.
- No automatic device reset, re-enumeration, USB seize, or forced interface ownership.
- Device topology, endpoint cadence, packet sizes, sample packing and routing remain unresolved until verified from the private original-driver analysis and descriptor evidence.

## Implementation gate

Before writing the mailbox header or wiring it to the HAL, review this contract against the exact AudioServerPlugIn callback/property threading model and the engine's ownership model. Then add C/C++ layout assertions and deterministic command/ack/status tests. Only after that should the two-process mapping and platform integration be attempted on the MacBook.
## Apple AudioServerPlugIn API review — 2026-12-15

The initial threading guidance needs one important distinction:

- Apple declares DoIOOperation as __attribute__((nonblocking)). Treat it, BeginIOOperation, and EndIOOperation as real-time I/O-path methods: no blocking mailbox waits, USB work, allocation, locks or logging there.
- Apple's StartIO documentation explicitly says the hardware may take as long as necessary in that call, provided it always returns success or failure. This is a lifecycle/control callback, not the per-cycle DoIOOperation callback. It may therefore wait for a bounded engine startup result if required by the host contract, but it must have a defined timeout/failure path so a dead engine cannot hang AudioServer indefinitely.
- StopIO is also a lifecycle callback. It must coordinate a safe stop and drain; do not move that work into DoIOOperation.
- A nominal sample-rate change is a device I/O configuration change. Apple documents that the plug-in must initiate it through the host's RequestDeviceConfigurationChange mechanism, and the actual state change occurs only when the host later calls PerformDeviceConfigurationChange. That callback may be deferred to another thread. Do not directly mutate stream format/rate state from an arbitrary property setter or the real-time callback.
- WillDoIOOperation is queried as part of starting I/O and is not called during the IO cycle. Use it to declare which operations the HAL plug-in performs, not as a place to start device work.

Implementation consequences:

1. Keep the audio ring operations bounded and independent of engine availability.
2. StartIO may submit START and wait for a bounded completion on its lifecycle thread; DoIOOperation must never wait for it.
3. StopIO submits STOP and coordinates drain before returning success; failure is surfaced if a safe stop cannot be confirmed.
4. Sample-rate requests use the host configuration-change handshake. The engine performs its controlled stop/change/restart only as part of the approved configuration-change sequence, and the HAL publishes the new format only after successful completion.
5. The exact StartIO/StopIO timeout values and host callback ordering must be validated on the target macOS version before implementation.

Apple references:
- AudioServerPlugInDriverInterface / DoIOOperation (declared nonblocking): https://developer.apple.com/documentation/coreaudio/audioserverplugindriverinterface/doiooperation
- StartIO (hardware may take as long as necessary, but must succeed or fail): https://developer.apple.com/documentation/coreaudio/audioserverplugindriverinterface/startio
- StopIO: https://developer.apple.com/documentation/coreaudio/audioserverplugindriverinterface/stopio
- RequestDeviceConfigurationChange (host gates I/O configuration changes; PerformDeviceConfigurationChange may be deferred): https://developer.apple.com/documentation/coreaudio/audioserverpluginhostinterface/requestdeviceconfigurationchange
- WillDoIOOperation (queried during start, not during I/O cycle): https://developer.apple.com/documentation/coreaudio/audioserverplugindriverinterface/willdoiooperation

## Shared status snapshot memory-model correction — 2026-12-15

A sequence counter by itself does **not** make concurrent non-atomic payload reads and writes legal in C or C++. A conventional seqlock sketch that copies ordinary struct fields while the writer updates them can still contain a language-level data race, even when the reader detects a changed sequence and discards the copy. Do not implement the status snapshot as a plain struct guarded only by an odd/even sequence marker.

Before implementation, choose and test one of these safe publication designs:

1. **Atomic payload fields:** make every concurrently accessed scalar field atomic, publish the completed update with release ordering, and have readers load fields atomically between bounded sequence checks. Validate the required atomic widths/alignment and lock-free properties on the target. The sequence marker detects mixed-version snapshots; the atomic fields eliminate data races.
2. **Ownership-swapped buffers:** use two fixed snapshot buffers and an explicit ownership/publication protocol that guarantees the writer never modifies the buffer currently being read. The protocol must account for a slow reader and must not wait or spin without a bound on any real-time path.

The single-outstanding command mailbox is different: its payload may remain ordinary fixed-width fields if the producer writes it before release-publishing the command sequence, the consumer acquire-observes that sequence, and the producer does not touch the payload again until it acquire-observes the matching release-published acknowledgement. This ownership interval must be explicit in code and tests.

Do not assume that C++ `std::atomic` or compiler atomics are automatically process-shared merely because they are lock-free. The eventual macOS mapping and cross-process behavior must be validated on the target. No mailbox or status ABI is approved for implementation until this memory-model and process-sharing review is complete.
