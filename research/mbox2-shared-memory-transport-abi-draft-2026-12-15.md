# Mbox 2 shared-memory transport ABI — design contract

Status: initial, hardware-independent ABI draft. It is not yet connected to the USB engine or Core Audio HAL.

## Purpose

Define a stable, pointer-free boundary between the ordinary user-space USB engine and the Core Audio AudioServerPlugIn. Both processes map the same region. The engine owns USB scheduling and the hardware clock; the HAL side consumes capture frames and submits playback frames. Neither side performs USB operations on the HAL I/O callback.

## ABI v1 layout

`protocol/include/mbox2/transport_abi.h` defines:

- A versioned header with magic, ABI version, header/region sizes and a generation counter.
- Runtime sample rate and active channel counts.
- Independent capture and playback ring capacities and byte offsets.
- Monotonic 64-bit capture producer/consumer counters and an independent hardware sample-time counter.
- Fixed maximum frame payloads of four capture floats and two playback floats. Active channel counts are negotiated at runtime; this does **not** assert that all four physical input sources are simultaneously streamed.
- Playback frames carry absolute sample time so writes can be addressed by time rather than assuming sequential HAL calls.

The header contains no pointers, platform handles, Objective-C/Swift types, or C++ standard-library objects. The shared counters are fixed-width integers and must only be accessed using acquire/release atomic operations. The implementation must verify that 64-bit atomics are lock-free on the target platform before enabling real-time use.

## Ownership and concurrency contract

- Capture is single-producer/single-consumer: the engine is the only writer; the HAL side is the only reader.
- Playback is time-addressed. HAL write submissions may be overlapping or nonsequential; the eventual implementation must define how concurrent writers are serialized or rejected before publishing frames. Do not assume Core Audio serializes all writes without validating its callback contract.
- The engine's hardware sample clock is independent of capture-ring occupancy. Ring fill level must never be used as the hardware clock.
- A generation change invalidates all previously published ring contents. On restart or stream-format change, both sides must observe the new generation before accepting frames.
- Ring counters are monotonic within a generation. Physical slot selection uses capacity modulo; counters are not stored as wrapped indices.
- Capture overrun must be counted and handled without blocking the HAL callback. Capture underrun returns silence and increments a counter. Playback gaps return silence; stale-generation frames are discarded. Exact recovery policy and counters are implementation work, not implicit ABI behavior.
- No allocation, locks, logging, waiting, USB calls, or blocking IPC in the HAL real-time I/O callback.

## Deliberate non-decisions

This draft does not encode USB endpoint numbers, interface numbers, alternate settings, packet sizes, isochronous cadence, feedback mode, sample packing, or a fixed input routing. Those require validated original-driver/descriptor evidence. It does not implement audio streaming or claim hardware operation.

The four-input/two-output frame capacity is a conservative storage ceiling based on the device's physical I/O description, not a claim that the device transports four simultaneous capture channels. Active channel counts remain runtime fields and must be set only after the original driver topology is decoded.

## Tests and next work

`transport_abi_tests.cpp` checks the fixed layout, offsets, frame payload sizes, counter access and basic region sizing; `transport_abi_c_compatibility_test.c` compiles the header as C11. `capture_ring.h` now provides bounded SPSC capture push/pop primitives with acquire/release publication, monotonic counters, power-of-two capacity validation, drop-newest-on-full behaviour and generation checks. `capture_ring_tests.cpp` exercises empty/full, ordered drain, repeated slot wraparound and stale-generation rejection. `playback_ring.h` adds absolute-sample-time slot storage; each slot uses atomic sequence, timestamp and sample-bit fields so a concurrent reader cannot race non-atomic payload memory. The writer must be serialized; the reader accepts a frame only when the sequence is stable and the stored timestamp exactly matches the requested sample time. Missing/gap/stale slots are reported to the caller, which must output silence. The playback slot snapshot currently uses sequentially consistent atomics for the first correctness-focused implementation; the target must pass a lock-free atomic check before real-time use.

Next engineering steps, in order:

1. Validate this ABI's layout on the MacBook's Apple Silicon toolchain and add a C compiler compatibility test.
2. Add multithreaded capture SPSC stress tests and explicit overrun/underrun counters; the current ring reports full/empty to its caller but does not yet publish telemetry counters.
3. Add concurrent playback reader/writer stress tests, verify lock-free atomic support on Apple Silicon, and decide whether the sequentially consistent slot protocol meets callback timing.
4. Add engine/HAL lifecycle and status counters, still independent of USB requests.
5. Only after original-driver analysis, add the Mbox-specific isochronous transport profile and hardware startup path.

The capture ring requires a quiesced stop/restart before changing generation or resetting counters. The single-producer/single-consumer ownership rule is mandatory; additional writers/readers are not supported by this first implementation. The ring contains no locks, allocation, logging or waits, but Apple Silicon lock-free atomic behaviour and callback timing still need measurement on the MacBook.

No device commands are issued by this ABI or its tests.


## Initial playback implementation

`protocol/include/mbox2/playback_ring.h` and `protocol/tests/playback_ring_tests.cpp` implement the first time-addressed playback slot model. The ring is indexed by absolute sample time modulo a power-of-two capacity; each slot also stores the full timestamp so an overwritten or missing time is never mistaken for valid audio. Slot sequence, timestamp and sample-bit fields are all atomic, avoiding a C++ data race during concurrent replacement/read. The initial implementation uses sequentially consistent operations for a straightforward correctness baseline. The writer must be externally serialized; multi-writer submission is not supported. A missing sample is an explicit result, not an implicit zero: the engine must supply silence.

This remains a first implementation. It has deterministic semantic tests, not a multithreaded race stress test, not a performance result, and not a verified cross-process mapping on macOS. The lock-free check is a gate, not a substitute for Apple Silicon validation.

## Concurrent stress-test additions

Two host-side stress tests now exercise the first ring implementations with separate producer/consumer threads:

- `capture_ring_stress_tests.cpp`: transfers 250,000 ordered frames through a 64-slot SPSC ring while the producer retries a full ring and the consumer verifies every sequence value and payload.
- `playback_ring_stress_tests.cpp`: concurrently writes and reads 250,000 absolute sample times through a 64-slot time-addressed ring. A read may legitimately report missing when the writer has already overwritten that slot; every successful read must have a matching timestamp and internally consistent stereo payload.

These tests are ordinary host-side correctness tests, not real-time performance benchmarks and not proof of cross-process shared-memory behaviour. They do not replace Apple Silicon lock-free checks or ThreadSanitizer runs on the MacBook.

## Ring event telemetry

The v1 header's former reserved tail is now four naturally aligned 64-bit event counters without changing the 104-byte header size or existing field offsets: capture overrun, capture underrun, playback missing-sample, and playback stale-generation events. Ring operations increment these with relaxed atomic fetch-add; they are diagnostics only and are not used for publication, clocking, or synchronization. Deterministic tests assert that the expected error paths increment their corresponding counters. Counters are generation-scoped by lifecycle policy and must be reset only while both sides are quiesced.


## Current implementation review — 2026-12-15

The initial host-side ring implementation is now present and CI has passed for the current audio-ring code:

- Capture SPSC push/pop uses release publication and acquire observation of the opposite side's counter. The producer drops the newest frame on full; it never advances the consumer-owned read index. The consumer returns EMPTY on underrun and increments the diagnostic event counter.
- Playback uses one externally serialized writer and one engine reader. All shared slot fields are accessed atomically; a sequence marker and exact absolute sample-time check prevent accepting a torn or overwritten slot. The writer is not multi-writer safe. The caller must serialize HAL block submissions before calling the per-frame write primitive.
- The playback missing-sample counter counts each read that cannot return the requested sample, including a slot currently being written and a timestamp mismatch. It is an event count, not a count of unique missing sample times.
- Event counters are relaxed atomic diagnostics only. They do not publish audio data, establish ordering, or provide a hardware clock.
- The 250,000-frame threaded tests are host correctness stress tests. They do not measure callback deadlines, validate process-shared mappings, or replace Apple Silicon ThreadSanitizer and lock-free checks.

### Current CI state

On commit 6fe884a2e4c4ede1a5980e8d5fcf95bda4f79c38, Protocol core tests run #60 and descriptor audit run #84 both completed successfully. The immediately preceding protocol run #58 failed because its playback test expected one missing event even though it had performed two missing reads. The assertion was corrected; run #60 passed.

### Remaining real-time safety gates

1. Check all atomic widths/alignment and lock-free status on the actual Apple Silicon target; fail closed if a required atomic is not lock-free.
2. Run ThreadSanitizer and longer stress tests on macOS.
3. Measure callback execution time and contention on the target; host CI cannot establish real-time suitability.
4. Add deterministic tests for sequence counter edge cases and playback writer serialization at the block-submission layer.
5. Review whether playback sequence counters need wrap handling; do not silently allow a sequence ABA after integer wrap.
6. Define bounded retry/fallback behavior for a reader observing an in-progress slot. A real-time reader must never spin waiting for the writer.
7. Keep generation changes and ring reset strictly quiesced on both sides.

The separate engine/HAL lifecycle and control contract is documented in `mbox2-engine-hal-lifecycle-control-contract-2026-12-15.md`. It remains design-only pending review of the exact AudioServerPlugIn threading/property model. No control mailbox implementation or hardware I/O has been added.


## Playback slot sequence exhaustion guard — 2026-12-15

The playback slot sequence marker is now fail-closed near unsigned 64-bit wrap. A writer refuses to begin a publication when the next odd/even sequence pair would overflow, returning `MBOX2_PLAYBACK_RING_SEQUENCE_EXHAUSTED` without modifying the slot. This prevents a theoretical sequence ABA caused by integer wrap.

Recovery is deliberately not automatic: stop both participants, quiesce the transport, reinitialise the affected slot/ring under a new lifecycle generation, then resume. The deterministic playback test seeds a slot at `UINT64_MAX - 1` and verifies that the write is rejected and the sequence remains unchanged. This is an edge-case correctness test, not a performance or target-platform validation.


## Capture counter exhaustion guard — 2026-12-15

Capture producer/consumer counters now fail closed at the terminal `UINT64_MAX` value rather than incrementing through unsigned wrap. The push and pop operations return `MBOX2_CAPTURE_RING_COUNTER_EXHAUSTED` without touching a slot when the relevant counter cannot advance. This is a practically unreachable lifetime limit, but it makes the documented monotonic-counter rule explicit in code.

Recovery requires both participants to quiesce and the transport generation/ring counters to be reinitialised together; neither side may reset its counter independently. Deterministic tests cover producer exhaustion and a deliberately injected wrapped/corrupt counter pair at the terminal consumer position. No live transport or hardware state is modified by this guard.


## Playback empty-slot validity — 2026-12-15

A zero-initialised playback slot has sequence marker zero and is now explicitly treated as unpublished/missing. Without this check, a read for absolute sample time zero could mistake the zero-filled shared-memory mapping for a real, submitted silent frame. The first successful write publishes sequence value two, so sequence zero is reserved as the empty-slot sentinel. The deterministic test now verifies that a fresh ring returns MISSING for sample time zero before any write. This is a protocol correctness rule; generation resets must initialise slots to sequence zero only while both participants are quiesced.


## Monotonic capture counter ordering — 2026-12-15

The capture SPSC operations now explicitly reject `write < read` before computing the unsigned distance. The ABI defines these counters as monotonic and non-wrapping within a generation; accepting a wrapped pair could otherwise make a corrupted state look like a small valid queue occupancy. Both producer and consumer return `MBOX2_CAPTURE_RING_COUNTER_EXHAUSTED` for this state. The deterministic test injects a wrapped pair and confirms that the producer fails closed. Counter reset remains a coordinated, quiesced lifecycle operation only.


## Playback slot collision ordering — 2026-12-15

The time-addressed playback writer now refuses a delayed older sample when its modulo-capacity slot already contains a newer absolute sample time. This prevents a late overlapping HAL block from evicting audio that is still pending for a later hardware sample time. A write for the exact same absolute sample time remains permitted, allowing a later overlapping submission to replace that sample. The rule is local to a slot collision; it does not impose global submission ordering or claim to resolve cross-callback writer concurrency. The writer remains single-writer/externally serialized. A deterministic test uses two sample times separated by exactly the ring capacity to exercise the collision and verifies that the newer sample survives.


## AudioServerPlugIn WriteMix concurrency gate — 2026-12-16

A separate Apple API review now records the remaining playback-writer contract: the public macOS 10.9 AudioServerPlugIn header describes ProcessMix as the full mix of all clients, ConvertMix as conversion of that mix, and WriteMix as the stage that puts data into the device ring buffer. It also identifies clients by inClientID and states that I/O operations run on real-time threads with deadlines. The documentation reviewed does not explicitly guarantee that WriteMix can never be invoked concurrently.

The current playback ring therefore retains its one externally serialized writer requirement. Its 250,000-frame stress test covers one writer against one reader only; it is not a multi-writer or HAL scheduling test. Do not add locks or waits to DoIOOperation. Before integration, prove the host's WriteMix invocation pattern with the complete API contract and a minimal multi-client HAL test, then either use one proven publisher or design a bounded nonblocking aggregation layer.

See [AudioServerPlugIn WriteMix concurrency and playback-ring contract](mbox2-audioserverplugin-writemix-concurrency-contract-2026-12-16.md). No ring code or hardware behaviour is changed by this research note.


## Matt's measured multi-client WriteMix behaviour — 2026-12-16

Matt's Eleven Rack diagnostics measured per-client WriteMix calls interleaving with non-monotonic absolute sample-time ranges when a second Core Audio client opens the device. The old FIFO append model misplaces those calls. His later implementation writes at mOutputTime.mSampleTime into a time-addressed ring, and his 1.0.2 commit records successful multi-client testing.

The Mbox playback ring already uses absolute sample-time slots. Its deterministic test now simulates two interleaved clients whose callback ranges arrive out of order, and confirms that writes land at their requested absolute timestamps rather than callback-arrival positions. Rewriting the same timestamp replaces only that timestamp.

This is a sequential interleaving test, not a simultaneous multi-writer race test. The ring still requires one serialized writer until Apple Silicon HAL callback threading is measured. The complete source comparison is in [Matt's measured multi-client WriteMix evidence](matt-eleven-rack-multiclient-writemix-evidence-2026-12-16.md).
