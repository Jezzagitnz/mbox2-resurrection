#include "mbox2/capture_ring.h"

#include <cassert>
#include <cstdint>

static Mbox2CaptureFrame frame(float value) {
    Mbox2CaptureFrame result{};
    result.samples[0] = value;
    result.samples[1] = -value;
    return result;
}

int main() {
    Mbox2TransportRegion region{};
    Mbox2CaptureFrame slots[4]{};
    region.capture_capacity_frames = 4;
    Mbox2AtomicStoreRelease(&region.generation, 1);

    Mbox2CaptureFrame out{};
    assert(Mbox2CaptureRingPop(&region, slots, &out, 1) == MBOX2_CAPTURE_RING_EMPTY);
    assert(Mbox2AtomicLoadAcquire(&region.capture_underrun_events) == 1);

    // Fill, then verify the explicit drop-newest full policy.
    for (int i = 0; i < 4; ++i) {
        const auto in = frame(static_cast<float>(i + 1));
        assert(Mbox2CaptureRingPush(&region, slots, &in, 1) == MBOX2_CAPTURE_RING_OK);
    }
    const auto overflow = frame(99.0f);
    assert(Mbox2CaptureRingPush(&region, slots, &overflow, 1) == MBOX2_CAPTURE_RING_FULL);
    assert(Mbox2AtomicLoadAcquire(&region.capture_overrun_events) == 1);

    // Drain in order and check payload visibility after acquire.
    for (int i = 0; i < 4; ++i) {
        assert(Mbox2CaptureRingPop(&region, slots, &out, 1) == MBOX2_CAPTURE_RING_OK);
        assert(out.samples[0] == static_cast<float>(i + 1));
        assert(out.samples[1] == -static_cast<float>(i + 1));
    }
    assert(Mbox2CaptureRingPop(&region, slots, &out, 1) == MBOX2_CAPTURE_RING_EMPTY);

    // Monotonic counters wrap slot selection, not the counters themselves.
    for (int i = 0; i < 12; ++i) {
        const auto in = frame(static_cast<float>(i + 10));
        assert(Mbox2CaptureRingPush(&region, slots, &in, 1) == MBOX2_CAPTURE_RING_OK);
        assert(Mbox2CaptureRingPop(&region, slots, &out, 1) == MBOX2_CAPTURE_RING_OK);
        assert(out.samples[0] == static_cast<float>(i + 10));
    }
    assert(Mbox2AtomicLoadAcquire(&region.capture_write_frame) == 16);
    assert(Mbox2AtomicLoadAcquire(&region.capture_read_frame) == 16);

    // Restart changes generation; stale participants must stop touching slots.
    Mbox2AtomicStoreRelease(&region.generation, 2);
    const auto next = frame(42.0f);
    assert(Mbox2CaptureRingPush(&region, slots, &next, 1) ==
           MBOX2_CAPTURE_RING_STALE_GENERATION);
    assert(Mbox2CaptureRingPop(&region, slots, &out, 1) ==
           MBOX2_CAPTURE_RING_STALE_GENERATION);
    assert(Mbox2CaptureRingPush(&region, slots, &next, 2) == MBOX2_CAPTURE_RING_OK);
    assert(Mbox2CaptureRingPop(&region, slots, &out, 2) == MBOX2_CAPTURE_RING_OK);
    assert(out.samples[0] == 42.0f);

    assert(!Mbox2CaptureRingCapacityIsValid(0));
    assert(!Mbox2CaptureRingCapacityIsValid(3));
    assert(Mbox2CaptureRingCapacityIsValid(4));

    // Monotonic counters fail closed rather than wrapping within a generation.
    Mbox2TransportRegion edge_region{};
    Mbox2CaptureFrame edge_slots[2]{};
    edge_region.capture_capacity_frames = 2;
    Mbox2AtomicStoreRelease(&edge_region.generation, 9);
    Mbox2AtomicStoreRelease(&edge_region.capture_write_frame, UINT64_MAX);
    Mbox2AtomicStoreRelease(&edge_region.capture_read_frame, UINT64_MAX);
    assert(Mbox2CaptureRingPush(&edge_region, edge_slots, &next, 9) ==
           MBOX2_CAPTURE_RING_COUNTER_EXHAUSTED);
    assert(Mbox2CaptureRingPop(&edge_region, edge_slots, &out, 9) ==
           MBOX2_CAPTURE_RING_EMPTY);

    // A wrapped/corrupt counter pair must fail closed at the terminal read value.
    Mbox2AtomicStoreRelease(&edge_region.capture_write_frame, 0);
    Mbox2AtomicStoreRelease(&edge_region.capture_read_frame, UINT64_MAX);
    assert(Mbox2CaptureRingPop(&edge_region, edge_slots, &out, 9) ==
           MBOX2_CAPTURE_RING_COUNTER_EXHAUSTED);

    // Counter order is monotonic; a wrapped pair must not be accepted.
    Mbox2AtomicStoreRelease(&edge_region.capture_write_frame, 0);
    Mbox2AtomicStoreRelease(&edge_region.capture_read_frame, UINT64_MAX);
    assert(Mbox2CaptureRingPush(&edge_region, edge_slots, &next, 9) ==
           MBOX2_CAPTURE_RING_COUNTER_EXHAUSTED);

    return 0;
}
