# Transport ABI v2 clock snapshot validation

The version-2 shared transport header contains:
- `hardware_sample_time`: absolute hardware sample index;
- `hardware_host_time`: host absolute-time tick value corresponding to that sample index;
- `hardware_clock_generation`: transport generation for the pair;
- `hardware_clock_sequence`: even/odd seqlock sequence protecting the tuple.

`Mbox2TransportClockPublish` is a single-writer, allocation-free publisher. `Mbox2TransportClockRead` is a bounded three-attempt reader: it never waits for the writer and returns BUSY if a coherent snapshot is not immediately available. It rejects snapshots from a stale transport generation.

The protocol-core workflow passed all 23 tests, including the C clock tests, C++ compatibility test, cross-process shared-memory test, and HAL bridge tests.

The USB engine still needs to populate the tuple from a trustworthy controller-frame/host-time anchor. This is clock-snapshot groundwork, not a working HAL zero timestamp.
