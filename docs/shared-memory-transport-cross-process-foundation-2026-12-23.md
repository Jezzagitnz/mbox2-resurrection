# Shared-memory transport: cross-process validation foundation

Date: 2026-12-23

## What is now covered

The existing transport ABI and ring primitives already define a pointer-free shared-memory region, four-channel float32 capture frames, sample-time-addressed stereo float32 playback slots, generation fencing, monotonic capture counters, and lock-free atomic publication. The new `transport_shared_memory_process_test.c` exercises the capture ring through a real POSIX shared-memory mapping inherited across `fork()`:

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
- production AudioServerPlugIn client registration and multi-client mixing;
- actual USB-to-ring or ring-to-HAL integration.

The current ABI is still a fixed-layout prototype. Its float32 HAL-side representation remains separate from the packed S24_3BE USB wire format. No shared-memory mapping is created by the app or driver at runtime in this change.

## Validation target

The new test is registered with CMake as `mbox2_transport_shared_memory_process_test`. It should run in the protocol-core CI matrix on supported POSIX hosts. A successful CI run moves the shared-memory transport from unimplemented to a tested cross-process foundation; production mapping and HAL integration remain open work.
