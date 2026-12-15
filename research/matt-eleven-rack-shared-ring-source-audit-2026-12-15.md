# Matt Eleven Rack shared-ring source audit — Mbox adaptation findings

Status: read-only source audit, 2026-12-15. Reviewed Matt Housley's current `main` source at the time of inspection, especially `ElevenRackBridge/ERAudioRing.h`, `ElevenRackBridge/erengine.c`, and `ElevenRackAudioPlugin/ElevenRackAudioPlugin.cpp`. This document records design findings only; no Matt source has been copied.

Upstream references:
- Ring: https://github.com/Matt-Housley/eleven-rack-driver/blob/main/ElevenRackBridge/ERAudioRing.h
- Engine: https://github.com/Matt-Housley/eleven-rack-driver/blob/main/ElevenRackBridge/erengine.c
- HAL plug-in: https://github.com/Matt-Housley/eleven-rack-driver/blob/main/ElevenRackAudioPlugin/ElevenRackAudioPlugin.cpp
- Transfer recovery PR #3 (still open at review time): https://github.com/Matt-Housley/eleven-rack-driver/pull/3
- Matt's explanation of ordinary USB open, security posture and architecture: https://github.com/Matt-Housley/eleven-rack-driver/issues/2#issuecomment-7697458821

## Confirmed reusable architecture

- Matt's actual audio transport uses a POSIX shared-memory object opened with `shm_open`, mapped with `mmap(MAP_SHARED)`, and detached with `munmap`. The HAL plug-in does not declare a Mach service in its Info.plist. Therefore the Mbox audio mapping should not be prematurely constrained to Mach IPC. A Mach service is one possible control-plane mechanism, not a prerequisite demonstrated by this upstream implementation.
- The engine owns ordinary IOUSBLib device/interface handles and is a separate user process. The HAL plug-in owns the Core Audio device/stream objects.
- Capture is a conventional SPSC FIFO: engine writes; HAL reads.
- Playback is indexed by absolute output sample time rather than callback arrival order. This is the correct concept to preserve for Core Audio's mixed output.
- The hardware clock is independent of capture FIFO occupancy. Preserve this distinction.
- Matt's code keeps the transport behind create/attach/close helpers, which is a useful abstraction boundary.
- The engine uses asynchronous isochronous USB request pools and callbacks. Preserve the ownership/drain/re-arm concepts, but rewrite all cadence and packet calculations for Mbox USB full-speed 1 ms frames.

## Important differences and hazards — do not copy blindly

### 1. Playback writer ownership is not proven

The current upstream `er_out_write_at()` copies float payload into the shared playback array with ordinary `memcpy`. It updates `outWriteMax` with an atomic load followed by an atomic store, not an atomic max operation.

That implementation assumes the HAL playback writes do not race. The sample-time addressing fixes ordering when callbacks arrive in a different sequence, but it does not by itself prove that concurrent WriteMix calls cannot write overlapping slots or race on `outWriteMax`.

The Mbox playback ring intentionally uses atomic slot publication and currently specifies one externally serialized writer. Do not replace it with plain shared `memcpy` based only on Matt's sample-time model. Before integration, determine the supported host callback concurrency and either:
- establish a bounded, real-time-safe single submission owner;
- prove and document the exact host serialization guarantee; or
- design and test a separately proven multi-writer protocol.

The engine reader also copies ordinary float payload while the HAL may overwrite the same absolute-time slot. The upstream source therefore does not provide the same explicit per-slot publication protocol as the Mbox draft. Preserve the Mbox slot-level correctness work unless target tests and a stronger protocol justify a change.

### 2. Shared-memory ABI validation is weaker than the Mbox draft

Upstream ring creation publishes a magic value last, which is a useful readiness pattern. However, the current helper:
- accepts an existing object based primarily on the magic value;
- does not validate the stored version, total mapping size, offsets, or alignment before use;
- grows an undersized existing object with `ftruncate`, rather than rejecting an incompatible stale layout;
- may clear/reinitialise an existing mapping when the magic is stale, without proving all other participants are detached/quiesced.

The attach path checks magic but not version or the full layout contract. The Mbox ABI's explicit magic/version/header-size/region-size/alignment validation and coordinated generation reset are deliberate improvements. Keep them.

### 3. Generation and restart coordination

The upstream code resets playback timeline fields from both engine startup and HAL StartIO to handle a persisted mapping with a new Core Audio sample-time origin. This addresses a real stale-timeline problem, but the reset is not a complete cross-process generation protocol.

Mbox should retain explicit generation ownership:
- create or attach only to a validated mapping;
- initialise all fields while participants are excluded;
- publish readiness last;
- reset rings only after both sides quiesce;
- reject stale transfer callbacks and stale HAL submissions by generation;
- never clear a live mapping merely because its magic/version looks old.

### 4. Attach work on the real-time callback

In the reviewed upstream source, `DoIOOperation` can call `TryAttachRing()` when no ring is attached. `TryAttachRing()` calls `shm_open`/`mmap` and logs on success. These are not appropriate operations for a strict nonblocking Mbox I/O callback. The open-source source is a useful architectural reference, not a blanket real-time safety certification.

Mbox should establish and validate the mapping on a non-real-time lifecycle/control path before enabling I/O. The callback must see either a ready immutable mapping/generation or a null/invalid state that produces silence/empty capture without attempting IPC, mapping, logging, or waiting.

### 5. Lifecycle and engine supervision

Matt's current app supervises the engine through a LaunchAgent and process lifecycle. The HAL plug-in itself does not synchronously start the engine in the reviewed StartIO implementation; it sets a shared streaming-requested hint. This separation is useful, but Mbox still needs an explicit, testable readiness and failure contract so StartIO cannot report a live stream merely because a hint was written.

The current upstream StartIO/StopIO code uses mutexes and logging in lifecycle methods, not as a pattern to copy into DoIOOperation. The Mbox control contract must define bounded startup/stop outcomes, in-flight USB drain, process death, and stale mapping recovery.

## Mbox adaptation decision

Adopt these upstream concepts:
- POSIX shared-memory transport as a viable candidate to prototype on macOS;
- distinct user-space USB engine and AudioServerPlugIn HAL;
- SPSC capture;
- absolute sample-time playback;
- hardware sample-time clock independent of ring occupancy;
- async isoch request pools, per-frame completion inspection, in-flight accounting, drain before restart;
- separate supervisor/status UI.

Retain Mbox-specific safeguards:
- versioned pointer-free ABI with explicit sizes and alignment;
- atomic slot publication and exact sample-time validation;
- strict single-writer rule until a concurrency-safe submission design is proven;
- generation-scoped reset and stale-callback rejection;
- bounded callback work and no mapping/IPC/logging in DoIOOperation;
- no USB seize, no USBDeviceReEnumerate/reset fallback, and no automatic device recovery sequence;
- USB 1.1 full-speed timing and Mbox-specific descriptors/protocol only.

## Next implementation gates

1. Prototype POSIX shared-memory create/attach on the actual M1 Pro and target macOS with two independent processes; test lock-free atomics at the mapped addresses.
2. Validate ABI mismatch, stale object, owner crash, engine restart, mapping replacement, and concurrent attach/detach.
3. Instrument WriteMix client/time ranges outside the real-time callback or with preallocated atomic diagnostics; never use logging or locks in the callback.
4. Establish single-writer playback submission ownership or prove a stronger design.
5. Port Matt's transfer recovery concepts only after Mbox endpoint topology, full-speed cadence, request sizes and original-driver startup behaviour are established.

No hardware or Mbox USB operations were performed. No Matt source was copied or adapted in this audit.
