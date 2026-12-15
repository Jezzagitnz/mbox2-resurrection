# Mbox 2 process-shared atomics and control mailbox review

Status: design review only. No control-mailbox ABI or cross-process mapping is implemented by this note. The audio ring remains the only current transport ABI. This review deliberately keeps lifecycle control separate from the audio header.

## Decision

Do not implement the command/status mailbox until its process-shared memory assumptions have been tested on the target macOS version and Apple Silicon machine.

The current transport header's compiler-atomic helpers are a useful host-side starting point, not proof that every field is safe in a cross-process mapping. The existing lock-free probes use aligned local stack variables. They do not prove that the actual shared mapping address, every field offset, and every atomic width used by the implementation are lock-free.

Use a C-compatible, fixed-width layout if/when the mailbox is implemented. Access every concurrently shared field atomically. Do not use a plain-payload seqlock.

## Recommended first mailbox shape

Keep command and status as separate cache-line-aligned structures in the control mapping. Do not append them to the v1 audio transport header.

### Command ownership protocol

One producer (HAL non-real-time control thread) and one consumer (engine control thread); at most one outstanding command.

Fields, provisionally:
- ABI magic, version, structure size
- command sequence
- acknowledged sequence
- opcode
- request identifier
- expected transport generation
- requested sample rate
- requested capture/playback channel counts
- result code and engine-completed request identifier

The payload can be ordinary fixed-width fields only while a strict ownership interval is observed:
1. Producer acquire-loads acknowledgement and confirms no command is outstanding.
2. Producer writes the complete payload.
3. Producer release-stores a new nonzero command sequence.
4. Consumer acquire-loads the sequence. If new, it copies/validates the payload and does not reread mutable producer data later.
5. Consumer performs the command on its non-real-time control thread.
6. Consumer writes the result fields, then release-stores the matching acknowledgement.
7. Producer acquire-loads acknowledgement before reusing the payload.

The producer must never overwrite an unacknowledged command. The consumer must never acknowledge before its documented completion point. Sequence wrap requires both processes to quiesce and reinitialise the mailbox; do not permit arithmetic wrap.

This is a single-producer/single-consumer protocol. Multiple HAL callers must be serialized in the HAL control plane before publishing.

### Status publication

Use atomic scalar payload fields plus a sequence marker, not a conventional seqlock over ordinary struct fields.

The writer:
1. Marks the status sequence as being updated (odd).
2. Atomically stores every status payload field.
3. Release-publishes the next even sequence.

The reader:
1. Acquire-loads the sequence; if odd, return the last cached snapshot or retry only a small fixed number of times on a non-real-time property/control path.
2. Atomically loads every payload field.
3. Acquire-loads the sequence again.
4. Accepts the snapshot only when both sequence reads match and are even.

The sequence marker detects a mixed-version snapshot. Atomic payload fields prevent C/C++ data races. A real-time I/O callback should not read this snapshot at all; it should use only the audio ring's bounded operations and a locally cached generation/configuration.

Potential status fields:
- lifecycle state (STOPPED, STARTING, RUNNING, STOPPING, FAULTED)
- last completed request identifier and result
- transport generation
- active sample rate and active channel counts
- hardware sample-time position
- transfer error, resubmission, in-flight request, capture overrun/underrun and playback-missing counters

Each scalar's width and alignment must be explicit. Avoid 64-bit atomics unless the target mapping passes the runtime lock-free test. If any required field is not lock-free, do not silently fall back to a library lock in a real-time path.

## Required platform validation

The following must be run on the actual M1 Pro MacBook Pro and supported macOS deployment target before accepting the mailbox:

1. Create a shared mapping with the exact intended production mechanism and alignment. Validate all offsets and addresses after mapping in both processes.
2. Call the compiler's lock-free query on the actual mapped addresses for every atomic width and field type used—not merely on local stack probes.
3. Confirm both processes map the same backing object and observe writes in both directions.
4. Run a producer/consumer stress test across process boundaries, including sequence progression, payload integrity, acknowledgement ownership, and repeated start/stop generations.
5. Run ThreadSanitizer where supported for in-process components. Treat it as supplementary; it does not prove interprocess correctness.
6. Test process death while a command is outstanding. The surviving process must detect timeout/death through a non-real-time supervision path; it must not spin indefinitely or reuse an unacknowledged payload.
7. Test stale generation, malformed ABI version/size, unknown opcodes, sequence exhaustion and partial initialisation. Fail closed.
8. Verify that the HAL's real-time callback path never waits for mailbox progress, takes a mutex, allocates, logs or performs IPC.

A lock-free query returning true is necessary but not sufficient: it does not by itself prove the mapping identity, correct ownership protocol, ABI compatibility, or application-level progress.

## Initialisation and shutdown ordering

- Create and size the shared mapping before either process publishes readiness.
- Initialise all fields and ring slots while both participants are excluded from access.
- Publish the ABI-ready marker last with release ordering.
- Each process validates magic, version, sizes, offsets, capacities, alignment and required lock-free operations before use.
- On shutdown, stop new command publication, stop audio scheduling, drain in-flight USB work, quiesce both ring participants, then invalidate the generation and release the mapping.
- A process restart must not assume the other process has stopped. Use explicit ownership/readiness and a fresh generation; never clear a live ring from one side.

## Failure policy

- Invalid ABI, unsupported version, invalid offsets/capacities, non-lock-free required atomics, stale generation or impossible counter ordering: reject attachment and report a diagnostic.
- Busy mailbox: reject or queue locally; never overwrite pending command payload.
- Engine crash or lost acknowledgement: timeout on a non-real-time path and transition to a visible fault state. Do not retry device control automatically.
- A failed stop/drain must leave resources quarantined until ownership is known; do not free buffers that may still be referenced by an in-flight request.
- No USB seize, device reset, re-enumeration or forced interface capture.

## Explicit non-goals

This review does not decide the final POSIX shared-memory API, launch/supervision mechanism, timeout values, mailbox opcode numbers, endpoint topology, USB packet cadence, sample packing or audio routing. Those require target testing and verified original-driver/device evidence.

## Relationship to the current ring ABI

The existing audio ABI is version 1 and remains unchanged by this design note. Its event counters are diagnostics only. The hardware sample clock is independent of capture-ring occupancy. The playback writer remains single-writer/externally serialized. The capture ring remains single-producer/single-consumer. No claim is made here that host CI proves Apple Silicon process-shared behavior.
