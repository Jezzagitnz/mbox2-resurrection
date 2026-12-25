# HAL audio bridge regression coverage

The pure adapter layer that a future AudioServerPlugIn `DoIOOperation` callback can call after obtaining a validated mapping is covered by `hal_audio_bridge_tests.c`:

- Four-channel capture FIFO data is copied into an interleaved float32 input buffer.
- Capture underruns explicitly zero-fill unavailable frames.
- Stereo WriteMix buffers are published at the absolute output sample time supplied by the host.
- Repeated writes for the same sample-time range overwrite the same positions rather than append in callback order.
- A delayed write cannot overwrite a slot containing a newer sample time.
- Stale transport generations and sample-time overflow are rejected.

The adapter performs no allocation, locking, Core Audio calls, USB calls, or mapping operations. It is not itself an AudioServerPlugIn implementation; object publication, stream properties, IO-cycle lifecycle, zero timestamp, and host notifications remain separate work.

The protocol-core CI run for this revision passed all 22 tests, including this bridge test and the C/C++ shared-memory layout checks.
