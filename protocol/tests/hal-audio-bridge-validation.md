# HAL audio bridge regression coverage

This file exists alongside the C test so the protocol-core workflow validates the current bridge revision when this branch is opened as a review.

The C test exercises the pure adapter layer that a future AudioServerPlugIn `DoIOOperation` callback can call after obtaining a validated mapping:

- Four-channel capture FIFO data is copied into an interleaved float32 input buffer.
- Capture underruns explicitly zero-fill the unavailable frames.
- Stereo WriteMix buffers are published at the absolute output sample time supplied by the host.
- Repeated writes for the same sample-time range overwrite the same positions rather than append in callback order.
- A delayed write cannot overwrite a slot containing a newer sample time.
- Stale transport generations and sample-time overflow are rejected.

The adapter performs no allocation, locking, Core Audio calls, USB calls, or mapping operations. It is not itself an AudioServerPlugIn implementation; object publication, stream properties, IO-cycle callbacks, zero timestamp, and host notifications remain separate work.
