# Matt Eleven Rack shared-ring and HAL data-path review — 15 December 2026

## Scope

Read-only review of Matt Housley's public `eleven-rack-driver` sources on `main`, focused on `ElevenRackBridge/ERAudioRing.h`, `ElevenRackBridge/erengine.c`, and `ElevenRackAudioPlugin/ElevenRackAudioPlugin.cpp`.

This is an architectural review only. No Matt source has been copied into Mbox 2, no macOS build was run, and no hardware was accessed.

Upstream references:
- [ERAudioRing.h](https://github.com/Matt-Housley/eleven-rack-driver/blob/main/ElevenRackBridge/ERAudioRing.h)
- [erengine.c](https://github.com/Matt-Housley/eleven-rack-driver/blob/main/ElevenRackBridge/erengine.c)
- [ElevenRackAudioPlugin.cpp](https://github.com/Matt-Housley/eleven-rack-driver/blob/main/ElevenRackAudioPlugin/ElevenRackAudioPlugin.cpp)
- [Matt PR #3](https://github.com/Matt-Housley/eleven-rack-driver/pull/3)

## 1. Data path established by source

The shared-memory header is designed to compile as both C and C++. It uses plain fixed-width integer fields and Clang/GCC `__atomic` builtins for cross-process counters. The engine creates/attaches the POSIX shared-memory object; the HAL plugin attaches when IO starts.

The two directions intentionally use different queue semantics:

- Capture is a single-producer/single-consumer FIFO: engine writes captured frames and Core Audio reads them using monotonic `inWrite` / `inRead` counters.
- Playback is time-addressed, not append-only FIFO: Core Audio's `WriteMix` writes at absolute sample-time positions in the output ring, publishes the furthest written sample time in `outWriteMax`, and the engine consumes from a playback head while maintaining target latency. Missing/unwritten positions are emitted as silence.

The engine also publishes a hardware frame counter independently of capture-ring consumption. This distinction matters: if the consumer stops draining capture, the FIFO write counter may stop advancing due to capacity, but the hardware timeline must continue to reflect device time.

## 2. What is reusable for Mbox 2

The reusable design principles are:

1. Keep the HAL/USB boundary explicit: the HAL exchanges audio with a transport; it does not own USB interfaces or submit USB transfers.
2. Use a versioned, fixed-layout shared-memory ABI with a magic value, version, channel counts, sample rate and explicit lifecycle/status fields.
3. Use monotonic frame counters and acquire/release atomic publication for cross-process producer/consumer state.
4. Define capture and playback semantics separately rather than forcing both directions into one generic FIFO.
5. Track the hardware clock independently of ring occupancy so Core Audio timing is not derived from a stalled consumer queue.
6. Define underrun, overrun, restart and discontinuity behaviour explicitly.
7. Keep the USB engine responsible for conversion between device packet format and the HAL-facing representation.

These are design patterns, not a reason to copy the Eleven Rack header wholesale.

## 3. Device-specific elements that must not transfer

The upstream ring fixes eight capture channels and six playback channels, with float32 interleaved samples. Those values are Eleven Rack-specific and are not Mbox 2 channel topology.

Mbox 2 has two analogue input channels plus two S/PDIF physical capture channels, but Linux's device quirk describes a stereo capture stream. The original driver's four stream-interface records still need decoding before the HAL's exposed capture-source model can be finalised. Therefore:

- Do not set Mbox ring channel constants to 8/6.
- Do not assume four simultaneous USB capture channels from the physical connectors.
- Do not assume the Mbox stream format is float32 on USB; float32 may be the internal HAL/ring format, while USB conversion must follow confirmed descriptors and original-driver evidence.
- Do not copy Eleven Rack's 32-bit USB lane encoding, channel order, sample-rate controls, or high-speed scheduling.
- Do not copy the upstream shared-memory name, bundle identifiers, branding, or application structure.

The Mbox HAL should expose only channel/source choices supported by the reconciled original-driver and descriptor evidence. Analogue should remain the primary capture path; S/PDIF is secondary.

## 4. Playback timeline implications

Matt's code documents why an append-only playback FIFO can be wrong for a multi-client AudioServerPlugIn: `WriteMix` calls may arrive with overlapping, backward, or gapped sample-time ranges. A time-addressed playback buffer avoids treating each callback as the next sequential block.

For Mbox 2, preserve this as an explicit design requirement to validate against the target Core Audio contract. A future implementation should specify:

- the sample-time coordinate used by HAL writes;
- how multiple client writes are combined or overlaid;
- how stale writes are rejected;
- how the engine chooses its read head and target latency;
- how unwritten ranges become silence;
- how ring wrap is distinguished from stale data;
- how StartIO/StopIO and engine restarts establish a new timeline origin.

Do not simply copy Matt's numeric target latency or ring capacity. Those depend on the Mbox scheduling cadence, latency goals and Core Audio behaviour.

## 5. Shared-memory ABI requirements for an Mbox implementation

Before writing the production ring, document and test the ABI:

- fixed-width fields only; no pointers, `size_t`, compiler-dependent enums, or C++ objects in shared layout;
- explicit alignment and layout assertions compiled from both C and C++;
- magic + version + byte-size validation on attach;
- reject incompatible mappings rather than silently interpreting stale layouts;
- explicit ownership of every producer/consumer counter;
- acquire/release ordering around published data and counters;
- a defined single-writer rule for every diagnostic field;
- restart generation/epoch so old sample-time data cannot be mistaken for a new stream;
- bounded handling of ring overrun, underrun and wrap;
- no allocation, blocking IPC, filesystem work or logging from the HAL IO callback.

Matt's header has a version field and magic check, and its comments require bumping both when the struct changes. The Mbox implementation should additionally make layout size and restart-generation policy explicit before shipping.

## 6. Lifecycle and concurrency cautions

The upstream code resets playback timeline counters when the engine or plugin starts a new IO epoch. That addresses stale sample-time state after process/session restart. Mbox should use a deliberate epoch transition rather than assuming shared memory has been freshly created each time.

The HAL plugin's ring attachment and lifecycle operations must remain outside the tight audio-copy loop. The real-time IO operation should do only bounded memory copies, counter updates and silence fill. Diagnostics should be sampled or published without logging in the callback.

The engine and HAL process can start or stop independently. The Mbox design therefore needs clear behaviour for:
- HAL starts before engine/ring exists;
- engine starts while HAL is already active;
- engine exits while HAL continues;
- stale shared-memory object from an earlier process remains;
- device disconnect/reconnect creates a new hardware stream epoch;
- sample-rate change requires coordinated stop, drain, reconfigure and restart.

## 7. PR #3 recovery ideas, with strict exclusions

Matt's PR #3 describes per-frame isochronous status inspection, recovery from transient errors, rescheduling requests that are too old, explicit failed-submit accounting, and abort/drain before teardown. These principles remain useful.

The PR also includes device reset/re-enumeration after repeated failures and logs an ordinary-open then seize fallback path. Both mechanisms are expressly excluded from Mbox 2. Mbox must use ordinary opens only; on access denial or unrecoverable transport failure it should stop cleanly and report the error. No seize, reset, re-enumeration, or forced capture.

The PR description says the changes passed a syntax check against stand-in headers but had not yet been built on macOS or tested on hardware at the time of review. Treat it as unvalidated upstream work, not a proven implementation.

## 8. Mbox-specific next engineering steps

1. Finish decoding the original stream table at `0x1dab0`, alternate table at `0x1db30`, and selector call sites for factory `0x45b2`.
2. Reconcile those findings with the saved Mbox configuration descriptors and Linux quirk.
3. Define the Mbox HAL channel topology only after that reconciliation.
4. Write a small hardware-independent shared-ring ABI and unit tests for wrap, overrun, underrun, epoch reset and producer/consumer ordering.
5. Add the C and C++ layout checks before integrating with AudioServerPlugIn.
6. Separately specify USB packed-sample conversion and full-speed frame packet cadence from confirmed endpoint data.
7. Integrate the ordinary-open USB engine and HAL bridge only after the pure transport and lifecycle tests exist.

## 9. Licensing and provenance

Matt Housley's project is MIT-licensed. The Mbox repository now preserves the upstream MIT text in `LICENSES/MIT-Matt-Housley.txt` and records scope in `docs/THIRD_PARTY_NOTICES.md`.

No source code from the files reviewed here has been copied. If any code is later copied or substantially adapted, preserve the upstream copyright and permission notice in the copied material, mark modifications, record the exact upstream commit and file paths, and keep those files clearly identified as MIT-derived. Independently written Mbox code remains under its designated project licence.

## 10. Validation status

- Read-only source inspection of the upstream files listed above.
- No source copied or adapted.
- No macOS build or test run.
- No USB hardware operation.
- No change to Mbox USB implementation.
