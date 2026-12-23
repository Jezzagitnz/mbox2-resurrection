# Transport ABI v2 clock snapshot validation

The version-2 shared transport header contains:
- `hardware_sample_time`: absolute hardware sample index;
- `hardware_host_time`: host absolute-time tick value corresponding to that sample index;
- `hardware_clock_generation`: transport generation for the pair;
- `hardware_clock_sequence`: even/odd seqlock sequence protecting the tuple.

`Mbox2TransportClockPublish` is a single-writer, allocation-free publisher. `Mbox2TransportClockRead` is a bounded three-attempt reader: it never waits for the writer and returns BUSY if a coherent snapshot is not immediately available. It rejects snapshots from a stale transport generation.

## Memory-ordering contract

The sequence counter uses explicit fences in addition to atomic field accesses:

- The writer stores the odd sequence value, then executes a release fence before changing the tuple. This prevents payload stores from becoming visible before the in-progress marker.
- The writer publishes the next even sequence value with release ordering after the tuple is complete.
- The reader starts with an acquire sequence load, reads the atomic tuple fields, then executes an acquire fence before its relaxed validation load. This keeps the payload reads before the final sequence check.

These fences are important on weakly ordered CPUs such as Apple Silicon. A release store by itself does not order later payload stores, and an acquire load by itself does not order earlier payload reads before the validation load.

A concurrent pthread stress test now checks that 500,000 publications preserve a deliberately correlated sample-time/host-time pair. It supplements the deterministic generation, BUSY, and sequence-exhaustion tests.

The latest protocol-core workflow passed all 27 CTest cases, including the concurrent clock stress test, packed-S24/float32 conversion, and packed-to-float ring bridge: https://github.com/Jezzagitnz/mbox2-resurrection/actions/runs/51323138882. This validates the C clock tests, C++ compatibility test, cross-process shared-memory clock read, HAL bridge tests, 500,000-update concurrent clock snapshot test, PCM conversion boundaries, and ring-to-ring capture/playback bridge.

The USB engine still needs to populate the tuple from a trustworthy controller-frame/host-time anchor. This is clock-snapshot groundwork, not a working HAL zero timestamp.


The new `usb_packet_ring_adapter.h` completes the bounded in-memory USB packet boundary. It converts two-frame AdaptiveRead completions into either packed capture ring, preserves sample time with byte-level zero-fill for short packets and full zero-fill for per-frame errors, and builds contiguous packed-S24 playback payloads from absolute sample times. Aggregate transfer failures remain explicit failures. Its tests include partial six-byte sample frames, per-frame errors, capture-capacity preflight, playback underruns and generation mismatch.