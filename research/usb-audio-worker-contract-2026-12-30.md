# Mbox 2 non-realtime USB audio worker contract

**Date:** 30 December 2026  
**Status:** implementation contract / design gate; no physical USB operation  
**Applies to:** PR #58 integration branch

## Purpose

The project has a tested protocol core, packed-S24 conversion, ring/bridge foundations, an IOUSBHost isochronous transport wrapper and immutable request timelines. It does not yet have a production audio worker that owns those pieces and runs a coordinated capture/playback cycle.

This document specifies the smallest safe worker boundary to implement next. It is intentionally not a claim that the worker exists or that the Mbox is streaming.

## Confirmed transport contract

Source review of `Mbox2IOUSBHostIsochronousTransport.swift` and `Mbox2USBFrameScheduler.swift` confirms:

- The transport is constructed with an already-open pipe and frame-clock object. It does not discover or open interfaces.
- `enqueueAudio(timeline:outboundPayload:completion:)` is the production-shaped submission API. It derives transaction byte counts and first USB frame from the mandatory immutable timeline.
- Interface 2 is playback OUT and requires four transactions per request. Interfaces 4 and 5 are capture IN and require two transactions per request.
- Each transaction is packed stereo S24_3BE: six bytes per sample frame; each transaction is bounded to 1–49 sample frames.
- A timeline carries interface number, nonzero generation, first absolute sample time, first USB frame and the expected sample-frame count for each transaction.
- The transport returns its own monotonically allocated request ID and retains its request buffer and transaction list until the IOUSBHost completion callback. It copies transaction metadata in that callback and dispatches payload copying plus the client completion to a non-realtime queue.
- `stopAcceptingRequests()` is admission control only. It does not abort, drain, or prove device-removal completion. The interface session must remain alive until all accepted requests have reached a proven terminal state.

These are source-level facts; they do not prove successful interface access or live device transfers.

## Worker ownership boundary

Add a dedicated engine/worker owner. Do not put audio scheduling into `Mbox2USBService`, which remains the companion app's discovery and diagnostic service.

The worker must:

1. Be created only by an explicit user-initiated engine start after the required interfaces have been opened by ordinary access. Never auto-open USB on app launch.
2. Own the interface sessions, endpoint pipes, transport instances, sample-clock anchor, generation, request-pool state, correlation table, ring adapters and worker queues for one engine generation.
3. Keep interface 2 playback and interfaces 4/5 capture as separate transport paths. A failure opening any required interface prevents engine start; do not silently publish a reduced channel count.
4. Use an injectable transport protocol/fake for all scheduler, completion, ring and teardown tests. Synthetic tests must not instantiate IOUSBHost objects or access hardware.
5. Keep all USB submission, payload conversion, ring movement and completion processing off CoreAudio realtime callbacks. Realtime callbacks may only perform bounded ring reads/writes and report underrun/overrun state through a lock-free or otherwise proven bounded mechanism.
6. Stop admitting requests before teardown. Do not destroy pipes or interface sessions while any accepted request may still be referenced by IOUSBHost or its completion path.

## Required request correlation

There are distinct ID namespaces. Never conflate them:

- **IOUSBHost transport request ID:** returned by `enqueueAudio`.
- **C adapter/request-pool request ID and slot index:** allocated by the existing C request pool.
- **Immutable timeline:** interface, generation, first sample time, first USB frame and expected per-transaction sample counts.

Before enqueue, the worker must allocate/reserve the C request-pool slot and create a correlation record keyed by the transport request ID once that ID is returned. The record retains the C slot index, C request ID and exact timeline. Handle the possibility that the transport completion is dispatched very quickly: the implementation must make correlation publication race-free (for example, use a preallocated worker-owned submission record with a submission token, or ensure completion is serialized behind the submit operation). Do not assume the callback cannot run before the caller stores the returned transport ID.

On completion:

1. Resolve the transport ID to exactly one live correlation record; reject unknown, duplicate or stale-generation completions without touching a recycled C slot.
2. Validate interface and timeline identity against the retained record.
3. Convert each returned transaction's scalar result into the C adapter's completion shape using the retained expected sample-frame counts, not callback timestamps or transferred byte counts.
4. Terminalize the C request-pool slot using its own C request ID/slot identity.
5. Remove the correlation record exactly once after the C adapter has accepted or rejected the terminal result.
6. Dispatch capture ring work and playback replenishment on the non-realtime worker queue.

The existing capture completion structure contains generation, transfer status, payload byte count and two frame records (offset, requested bytes, transferred bytes, expected sample frames and status). It does not supply the IOUSBHost request ID, C request ID/slot index or absolute sample-time anchor. Those must come from the worker's retained correlation record.

## Capture scheduling and pairing

- Interface 4 and interface 5 each produce a two-transaction capture request.
- Keep independent transport/request-pool correlation for the two interfaces.
- Preserve the common generation and sample-time domain across both capture pairs.
- Push each completed pair to its corresponding capture ring only after validating transfer status, transaction statuses, offsets, byte counts and expected sample-frame counts.
- The ABI-v2 capture FIFO is four-channel interleaved. Drain only the common contiguous sample range present in both pair rings; never advance one pair's consumer independently and then fabricate missing samples for the other.
- A short/failed transaction must be represented as a discontinuity or dropped range according to an explicit policy. It must not shift the absolute timeline or silently reuse old samples.
- Generation change invalidates all outstanding correlation and ring data from the previous generation. Late completions must be discarded safely, while their storage remains retained until IOUSBHost's lifetime contract permits release.

## Playback scheduling

- Playback is interface 2 OUT and has four USB transactions per request.
- The worker reads time-addressed stereo playback data for the exact timeline range, converts/serializes it to packed S24_3BE, and supplies a payload whose byte count exactly matches the timeline-derived transaction geometry.
- Do not assume an append-only FIFO is sufficient for multi-client CoreAudio WriteMix scheduling. Preserve absolute sample-time semantics in the playback adapter.
- If the required sample range is not available, apply an explicit bounded underrun policy (silence/stop/discontinuity as decided by the engine contract); never submit stale samples as if they belonged to the requested time.
- Keep feedback/packet-size handling explicit and testable. Do not infer a feedback value from completion callback timing.

## Clock and generation rules

- Establish a hardware clock anchor from a valid controller microframe/host-time sample and a known audio sample-time association.
- Project scheduled USB frame numbers from that anchor using the tested scheduler. Completion timestamps are observations only; they are not a replacement clock anchor.
- Use a single nonzero generation per engine start. Increment or replace it on restart/reinitialisation; never reuse an old generation while completions from it can still arrive.
- A timeline must be fully validated before enqueue. On missing/invalid clock data, sample time, generation or transaction geometry, stop scheduling rather than guessing.
- The first request's sample-time origin must be explicitly tied to the CoreAudio engine's sample-time domain. The current code does not yet prove that mapping; this remains a required integration decision and test.

## Lifecycle state machine

Use one serialized owner state, with at least:

`stopped -> opening -> priming -> running -> stopping -> drained -> stopped`

Failure/removal may transition from opening, priming or running to stopping, but must not skip request terminalisation.

- `opening`: ordinary interface access only; no transfers until all required interface sessions/pipes are valid.
- `priming`: establish clock anchor, allocate rings/request slots, and queue only valid generation-tagged requests.
- `running`: schedule bounded work while all required interfaces and ring paths remain healthy.
- `stopping`: reject new work and call `stopAcceptingRequests()` on every transport. Keep all session and request storage alive.
- `drained`: enter only after every accepted request has a documented terminal callback or a separately verified cancellation/removal completion guarantee. The current wrapper does not implement abort/drain semantics, so do not claim this state from a timeout alone.
- `stopped`: release pipes and interface sessions only after the drained condition is satisfied.

A watchdog timeout may report a stuck shutdown, but it must not free memory or destroy the session to make the timeout disappear.

## Synthetic acceptance tests before any hardware integration

The injectable worker must pass tests for:

1. Correct interface/direction/request geometry: interface 2 OUT/four transactions; interfaces 4 and 5 IN/two transactions.
2. Transport ID to C request ID/slot/timeline correlation, including immediate completion before submit returns.
3. Out-of-order completions across interfaces and within one interface.
4. Duplicate, unknown, stale-generation and post-stop completions.
5. Partial transaction, transfer-level error, per-transaction error, short payload and offset mismatch.
6. Capture pair alignment: unequal pair-ring fill levels drain only the common contiguous range.
7. Playback time-addressed reads, exact packed-S24 payload size, underrun and ring wrap.
8. Sample-time and USB-frame overflow, invalid/missing clock anchor and generation rollover.
9. Stop racing with completion, enqueue failure racing with completion, exactly-once terminalisation and retained storage.
10. Device removal at each lifecycle stage, without assuming undocumented callback delivery.

Tests must assert that every C request slot is terminalized at most once and never reused while an earlier transport completion can still refer to it.

## Open implementation gates

Do not fill these gaps by guessing:

- The exact C request-pool and capture-pair ring adapter function signatures must be read from the current integration source before coding the bridge.
- The mapping from CoreAudio sample time to the first USB hardware frame needs an explicit anchor/priming policy.
- Apple IOUSBHost abort, device-removal and completion lifetime guarantees need source-backed confirmation or a controlled disposable test. Until then, retain the current conservative no-abort policy.
- The production shared-memory region owner/discovery/permissions/lifecycle remains separate work; the CI-only `/tmp` socket and LaunchAgent are not production IPC.
- Interface ownership remains unresolved. No worker may be used to bypass ordinary USB access.

## Next implementation sequence

1. Read the current C request-pool, capture-ring and playback adapter headers/implementations; record their exact contracts in the worker source comments.
2. Implement a pure Swift worker state machine and fake transport first, with request correlation and exactly-once completion tests.
3. Implement capture pair completion/drain and time-addressed playback against the existing adapters.
4. Add the real IOUSBHost transport adapter only after the synthetic worker passes and ordinary interface access is proven.
5. Integrate the worker with the production HAL/shared-memory owner only after lifecycle and sample-time mapping tests pass.

**Hardware boundary:** this design pass performed no Mbox USB operation, opened no interface, sent no USB request and changed no device state.


## Exact C adapter contract audit — 30 December 2026

The C headers were inspected after the initial contract was written. The principal adapter entry points are now known; this is no longer an unspecified-signature gate.

### Capture pool and adapter

Header: `protocol/include/mbox2/adaptive_read_request_pool.h`

- `Mbox2AdaptiveReadRequestPoolInit(pool, slots, capacity, generation)`
- `Mbox2AdaptiveReadRequestPoolAcquire(pool, slots, &slotIndex, &requestId)`
- `Mbox2AdaptiveReadRequestPoolPublish(pool, slots, slotIndex, requestId, plan[2])`
- `Mbox2AdaptiveReadRequestPoolMarkSubmitted(pool, slots, slotIndex, requestId)`
- `Mbox2AdaptiveReadRequestPoolComplete(pool, slots, slotIndex, requestId, generation, transferStatus, actualBytes[2], frameStatus[2])`
- `Mbox2AdaptiveReadRequestPoolRelease(pool, slots, slotIndex, requestId)`

The capture pool uses a 64-bit generation and 64-bit C request ID. It has no advance-generation API. Do not mutate its generation while requests are submitted; either drain all requests before reinitialising the pool, or add and test a deliberate generation-retirement API that preserves submitted slot storage.

Header: `protocol/include/mbox2/usb_packet_ring_adapter.h`

- `Mbox2AdaptiveReadCompletionPushCaptureRing(pair, ring, slots, completion, payload, payload_capacity, expected_generation, &zero_filled_sample_frames)`
- `Mbox2PackedCapturePairReadyFrames(pair, interface4, interface5, expected_generation, &ready_frames)`
- `Mbox2PackedCapturePairRead(pair, interface4, slots4, interface5, slots5, output, frame_count, expected_generation)`

The pair state owns one shared read cursor. Each interface has its own producer/write cursor. The adapter validates the complete two-frame completion and total ring capacity before writing; short/per-frame-failed data is zero-filled to the expected frame count and reported as partial. PairRead advances the common cursor only after copying both stereo pairs into four-channel frames. This confirms the shared-cursor design, rather than requiring a separate worker-maintained common cursor.

### Playback pool and adapter

Headers: `protocol/include/mbox2/async_write_request_pool.h`, `async_write_batch.h`, `usb_packet_ring_adapter.h`.

- `Mbox2AsyncWriteComposeBatch(..., &fractionalAccumulator, playbackRing, playbackSlots, &nextSampleTime, expectedGeneration, &batch)` creates a four-packet, time-addressed batch from the packed playback ring.
- `Mbox2AsyncWriteRequestPoolInit(pool, slots, capacity, generation)`
- `Mbox2AsyncWriteRequestPoolAcquire(pool, slots, &slotIndex, &requestId)`
- `Mbox2AsyncWriteRequestPoolPublish(pool, slots, slotIndex, requestId, &batch)`
- `Mbox2AsyncWriteRequestPoolMarkSubmitted(pool, slots, slotIndex, requestId)`
- `Mbox2AsyncWriteRequestPoolComplete(pool, slots, slotIndex, requestId, generation, transferStatus, actualBytes[4])`
- `Mbox2AsyncWriteRequestPoolRelease(pool, slots, slotIndex, requestId)`
- `Mbox2PackedPlaybackRingCopyUSBPacket(state, slots, firstSampleTime, frameCount, expectedGeneration, destination, destinationCapacity, &missingSampleFrames)` copies one contiguous packet; the batch composer is the more direct four-packet path.

The playback request pool uses a **32-bit generation**, while the Swift timeline and packed playback ring use 64-bit generations. The worker must reject a generation that cannot be represented as `uint32_t`; it must not silently truncate it. The playback pool has an explicit `Mbox2AsyncWriteRequestPoolAdvanceGeneration` that keeps submitted old-generation slots reserved until their completion retires them. The capture pool does not have the equivalent API, so capture shutdown/restart needs a drain-before-reinitialise rule unless that API is added.

### Important composition boundary

The C playback composer already handles packet pacing, absolute sample-time reads and zero-fill silence for missing playback samples. Do not reimplement those algorithms in Swift. The Swift worker should validate the returned four packet lengths, concatenate the four exact packet byte arrays into the IOUSBHost payload in transaction order, and construct a timeline from the same frame plan/sample range. Verify the C frame count and Swift timeline's transaction geometry match before enqueue.

For capture, convert the Swift transport result to `Mbox2AdaptiveReadCaptureCompletion` using the retained timeline's two expected sample-frame counts and each transaction's returned offset/requested/transferred/status fields. Set `payload_bytes` to the exact copied receive buffer length. Do not substitute callback timestamps for the timeline.

### Revised open gates

- Exact C request-pool and ring adapter signatures are now documented above.
- Still open: how the Swift/Objective-C boundary safely owns and calls the C inline APIs, including stable storage for the pool structs and their slot arrays.
- Still open: a capture-pool restart policy (drain before reinitialise, or a tested generation-retirement extension).
- Still open: playback 64-bit-to-32-bit generation range enforcement.
- Still open: CoreAudio sample-time to USB-frame anchor/priming policy and IOUSBHost cancellation/removal callback guarantees.


## Race-safe submission refinement — source-verified

The current transport implementation provides a concrete way to close the fast-completion race without a lock-heavy correlation table:

- `Mbox2IOUSBHostIsochronousTransport` accepts an injected `completionQueue`; its default is a serial `DispatchQueue`.
- The IOUSBHost callback copies transaction metadata, then uses `completionQueue.async` to copy the payload and invoke the client completion.
- Therefore the worker can inject its own serial event queue as the transport completion queue and perform every submit/correlation mutation on that same queue.

Required submission order on that one serial queue:

1. Acquire and publish the C request-pool slot.
2. Mark the C slot submitted before calling IOUSBHost. This makes an immediate completion legal to terminalize.
3. Allocate a worker-local submission token and retain a record containing interface, pool kind, C slot index, C request ID, generation and immutable timeline.
4. Call `enqueueAudio`; the completion closure captures the local token (not a not-yet-known transport ID) and enqueues/handles the completion on the same serial worker queue.
5. When `enqueueAudio` returns, bind its transport request ID to that retained record before the serial queue can execute the queued completion event.
6. In the completion handler, verify both the token and returned transport ID against the record, then terminalize the C slot exactly once and remove both correlation entries.

Because the completion is dispatched asynchronously onto the same serial queue, it cannot run between steps 4 and 5 while the submit operation is still executing on that queue. This is a source-level ordering guarantee from the current wrapper, not a claim about hardware callback timing. Do not pass a concurrent queue or a different completion queue to the transport.

If `enqueueAudio` throws after the C slot was marked submitted, the worker must terminalize that slot through the pool's documented failed-transfer completion path and release it; it must not call the pre-submit Cancel path on a submitted slot. Verify this failure path with a synthetic transport that throws before accepting a request.

This refinement replaces the earlier open-ended race suggestion with a specific, testable serial-queue protocol. It does not alter the separate teardown rule: accepted requests still retain their storage until their completion/lifetime contract is satisfied.
