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

`transport_abi_tests.cpp` checks the fixed layout, offsets, frame payload sizes, counter access and basic region sizing without macOS frameworks or hardware. This is a layout smoke test, not yet a concurrent ring stress test.

Next engineering steps, in order:

1. Validate this ABI's layout on the MacBook's Apple Silicon toolchain and add a C compiler compatibility test.
2. Implement capture SPSC ring operations and stress tests for wraparound, full/empty, overrun and generation reset.
3. Implement time-addressed playback storage with explicit writer serialization and tests for overlapping/nonsequential sample-time writes, gaps and stale generations.
4. Add engine/HAL lifecycle and status counters, still independent of USB requests.
5. Only after original-driver analysis, add the Mbox-specific isochronous transport profile and hardware startup path.

No device commands are issued by this ABI or its tests.
