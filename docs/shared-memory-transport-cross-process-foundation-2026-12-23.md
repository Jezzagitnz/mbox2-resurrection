# Shared-memory transport: cross-process validation foundation

Date: 2026-12-23

## What is now covered

The existing transport ABI and ring primitives define a pointer-free shared-memory region, four-channel float32 capture frames, sample-time-addressed stereo float32 playback slots, generation fencing, monotonic capture counters, and lock-free atomic publication. A pure layout validator checks ABI identity, header and mapping bounds, supported sample rates/channel counts, power-of-two ring capacities, offset alignment, and ring overlap before either side follows shared offsets. The new `hal_audio_bridge.h` adds allocation-free, lock-free helpers for copying the four-channel capture FIFO into a HAL input buffer (zero-filling underruns) and publishing stereo WriteMix buffers at their absolute sample times. The `transport_shared_memory_process_test.c` exercises both ring directions through a real POSIX shared-memory object. After `fork()`, the child independently reopens the named object with `shm_open()` and maps it again; the test therefore does not rely solely on an inherited mapping. The `transport_layout_tests.c` and C++ compatibility test validate malformed and valid layouts in both language modes. `hal_audio_bridge_tests.c` verifies capture zero-fill, sample-time-addressed playback overwrites, stale-write rejection, generation fencing, and overflow handling:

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

The process test is registered as `mbox2_transport_shared_memory_process_test`; C and C++ layout tests are registered as `mbox2_transport_layout_tests` and `mbox2_transport_layout_cpp_compatibility_test`. The first two new tests passed in the 20/20 protocol-core run. The C++ compatibility and HAL bridge tests were added afterwards and are awaiting their own CI result. Passing these tests validates the ABI/ring foundation only; production mapping and HAL integration remain open work.
