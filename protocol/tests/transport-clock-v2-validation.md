# Transport ABI v2 clock snapshot validation

This note accompanies the protocol-core CI validation of the version-2 shared transport header.

The ABI now includes:
- `hardware_sample_time`: absolute hardware sample index;
- `hardware_host_time`: host absolute-time tick value corresponding to that sample index;
- `hardware_clock_generation`: transport generation for the pair;
- `hardware_clock_sequence`: even/odd seqlock sequence protecting the tuple.

`Mbox2TransportClockPublish` is a single-writer, allocation-free publisher. `Mbox2TransportClockRead` is a bounded three-attempt reader: it never waits for the writer and returns BUSY if a coherent snapshot is not immediately available. It rejects snapshots from a stale transport generation.

The test does not claim that the USB engine already supplies a correct controller-frame/host-time anchor. That source and the Core Audio zero-timestamp conversion remain integration work.
