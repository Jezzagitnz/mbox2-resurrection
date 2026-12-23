# Shared-memory transport: cross-process validation foundation

Date: 2026-12-23

## What is now covered

The version-2 transport ABI and ring primitives define a pointer-free shared-memory region, four-channel float32 capture frames, sample-time-addressed stereo float32 playback slots, generation fencing, monotonic capture counters, and lock-free atomic publication. The header now includes a seqlock-protected hardware clock tuple: generation, absolute sample time, and host absolute-time ticks. A pure layout validator checks ABI identity, header and mapping bounds, supported sample rates/channel counts, power-of-two ring capacities, offset alignment, and ring overlap before either side follows shared offsets. The new `transport_clock.h` publishes a coherent sample-time/host-time pair and reads it with at most three seqlock attempts; a real-time reader returns BUSY rather than waiting for a writer. The new `hal_audio_bridge.h` adds allocation-free, lock-free helpers for copying the four-channel capture FIFO into a HAL input buffer (zero-filling underruns) and publishing stereo WriteMix buffers at their absolute sample times. The `transport_shared_memory_process_test.c` exercises both ring directions through a real POSIX shared-memory object. After `fork()`, the child independently reopens the named object with `shm_open()` and maps it again; the test therefore does not rely solely on an inherited mapping. The `transport_layout_tests.c` and C++ compatibility test validate malformed and valid layouts in both language modes. `transport_clock_tests.c` verifies coherent publication, generation fencing, bounded BUSY behavior, and sequence exhaustion. `hal_audio_bridge_tests.c` verifies capture zero-fill, sample-time-addressed playback overwrites, stale-write rejection, generation fencing, and overflow handling:

1. The parent creates a private `shm_open()` object with mode 0600 and sizes it to the shared region.
2. Both processes map the same bytes with `MAP_SHARED`.
3. The child consumes 16,000 capture frames through the normal acquire/release ring API, then publishes 16,000 playback frames through the sample-time ring while the parent reads them.
4. The parent publishes the same frames through the normal producer API.
5. Every capture sample pair is checked in sequence, and every playback sample is checked at its absolute sample time. The test fails on missing, reordered, or corrupted frames in either direction.
6. The test verifies lock-free 32-bit and 64-bit atomic support before attempting cross-process publication, then unmaps, closes, and unlinks the test object.

This is a bidirectional process-boundary regression test, not just a two-thread stress test. It does not open USB, start Core Audio, or require an Mbox 2.

## What this does not claim

This is not yet the production engine/HAL shared-memory service. It does not define or implement:

- production shared-memory naming, discovery, authentication, or lifecycle;
- AudioServerPlugIn client registration and per-client mixing;
- real-time wakeup/notification strategy;
- crash recovery, stale-owner cleanup, or restart negotiation;
- AudioServerPlugIn client registration and per-client mixing;
- actual USB-to-ring or ring-to-HAL integration.

The current ABI is still a fixed-layout prototype. Its float32 HAL-side representation remains separate from the packed S24_3BE USB wire format. No shared-memory mapping is created by the app or driver at runtime in this change.

## Validation target

The process test is registered as `mbox2_transport_shared_memory_process_test`; C and C++ layout tests are registered as `mbox2_transport_layout_tests` and `mbox2_transport_layout_cpp_compatibility_test`. The current protocol-core run passed all 27 CTest cases, including the ABI v2 clock snapshot, explicit weak-memory ordering fences, a clock read through the child's independently reopened shared-memory mapping, the 500,000-update concurrent clock stress test, PCM conversion, and packed-to-float ring bridging: https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51323138882. `pcm_conversion.h` converts four-channel packed S24_3BE capture to float32 HAL frames and stereo float32 playback to packed S24_3BE. `pcm_ring_bridge.h` now drains the two packed capture pairs into the shared float32 capture FIFO and converts absolute-time float32 playback frames into the packed USB playback ring. The bridge is tested in both C and C++ compilation, but it is not yet wired into the live USB process or AudioServerPlugIn lifecycle.


The new `usb_packet_ring_adapter.h` now provides the tested isochronous completion edge: two-frame AdaptiveRead metadata/payload can be copied into a packed capture ring with strict bounds and capacity preflight; short or errored frames preserve the requested sample timeline through zero-fill. The playback side can produce a contiguous packed-S24 USB OUT payload for an explicit absolute sample-time range, with missing frames rendered as silence. This remains an in-memory adapter; the live IOUSBHost callback/worker orchestration is the next integration step.