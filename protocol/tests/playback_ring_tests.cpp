#include "mbox2/playback_ring.h"

#include <cassert>
#include <cstdint>

static Mbox2PlaybackFrame frame(uint64_t time, float left, float right) {
    Mbox2PlaybackFrame result{};
    result.sample_time = time;
    result.samples[0] = left;
    result.samples[1] = right;
    return result;
}

int main() {
    Mbox2TransportRegion region{};
    Mbox2PlaybackSlot slots[4]{};
    region.playback_capacity_frames = 4;
    Mbox2AtomicStoreRelease(&region.generation, 3);

    Mbox2PlaybackFrame out{};
    // Zero-initialised slots are empty, including requested sample time zero.
    assert(Mbox2PlaybackRingRead(&region, slots, 0, 3, &out) ==
           MBOX2_PLAYBACK_RING_MISSING);
    assert(Mbox2PlaybackRingRead(&region, slots, 100, 3, &out) ==
           MBOX2_PLAYBACK_RING_MISSING);

    // Non-sequential writes are addressed by absolute sample time.
    const auto a = frame(100, 0.1f, -0.1f);
    const auto b = frame(102, 0.2f, -0.2f);
    const auto c = frame(101, 0.3f, -0.3f);
    assert(Mbox2PlaybackRingWrite(&region, slots, &a, 3) == MBOX2_PLAYBACK_RING_OK);
    assert(Mbox2PlaybackRingWrite(&region, slots, &b, 3) == MBOX2_PLAYBACK_RING_OK);
    assert(Mbox2PlaybackRingWrite(&region, slots, &c, 3) == MBOX2_PLAYBACK_RING_OK);

    assert(Mbox2PlaybackRingRead(&region, slots, 100, 3, &out) == MBOX2_PLAYBACK_RING_OK);
    assert(out.samples[0] == 0.1f);
    assert(Mbox2PlaybackRingRead(&region, slots, 101, 3, &out) == MBOX2_PLAYBACK_RING_OK);
    assert(out.samples[0] == 0.3f);
    assert(Mbox2PlaybackRingRead(&region, slots, 102, 3, &out) == MBOX2_PLAYBACK_RING_OK);
    assert(out.samples[0] == 0.2f);

    // A gap is reported as missing; caller supplies silence.
    assert(Mbox2PlaybackRingRead(&region, slots, 103, 3, &out) ==
           MBOX2_PLAYBACK_RING_MISSING);
    assert(Mbox2AtomicLoadAcquire(&region.playback_missing_events) == 3);

    // Overlapping block writes replace matching sample times, not FIFO positions.
    const auto overlap1 = frame(104, 0.4f, -0.4f);
    const auto overlap2 = frame(105, 0.5f, -0.5f);
    const auto overlap3 = frame(102, 0.6f, -0.6f);
    assert(Mbox2PlaybackRingWrite(&region, slots, &overlap1, 3) == MBOX2_PLAYBACK_RING_OK);
    assert(Mbox2PlaybackRingWrite(&region, slots, &overlap2, 3) == MBOX2_PLAYBACK_RING_OK);
    assert(Mbox2PlaybackRingWrite(&region, slots, &overlap3, 3) == MBOX2_PLAYBACK_RING_OK);
    assert(Mbox2PlaybackRingRead(&region, slots, 102, 3, &out) == MBOX2_PLAYBACK_RING_OK);
    assert(out.samples[0] == 0.6f);
    assert(Mbox2PlaybackRingRead(&region, slots, 104, 3, &out) == MBOX2_PLAYBACK_RING_OK);
    assert(out.samples[0] == 0.4f);
    assert(Mbox2PlaybackRingRead(&region, slots, 105, 3, &out) == MBOX2_PLAYBACK_RING_OK);
    assert(out.samples[0] == 0.5f);

    // A delayed older block must not evict a newer sample in the same slot.
    const auto newer = frame(200, 0.7f, -0.7f);
    const auto delayed = frame(196, 0.8f, -0.8f); // Same slot at capacity 4.
    assert(Mbox2PlaybackRingWrite(&region, slots, &newer, 3) ==
           MBOX2_PLAYBACK_RING_OK);
    assert(Mbox2PlaybackRingWrite(&region, slots, &delayed, 3) ==
           MBOX2_PLAYBACK_RING_STALE_SAMPLE);
    assert(Mbox2PlaybackRingRead(&region, slots, 200, 3, &out) ==
           MBOX2_PLAYBACK_RING_OK);
    assert(out.samples[0] == 0.7f);

    // Rewriting the exact same absolute sample time is allowed.
    const auto replacement = frame(200, 0.9f, -0.9f);
    assert(Mbox2PlaybackRingWrite(&region, slots, &replacement, 3) ==
           MBOX2_PLAYBACK_RING_OK);
    assert(Mbox2PlaybackRingRead(&region, slots, 200, 3, &out) ==
           MBOX2_PLAYBACK_RING_OK);
    assert(out.samples[0] == 0.9f);

    Mbox2AtomicStoreRelease(&region.generation, 4);
    assert(Mbox2PlaybackRingRead(&region, slots, 104, 3, &out) ==
           MBOX2_PLAYBACK_RING_STALE_GENERATION);
    assert(Mbox2AtomicLoadAcquire(&region.playback_stale_generation_events) == 1);
    assert(Mbox2PlaybackRingWrite(&region, slots, &a, 3) ==
           MBOX2_PLAYBACK_RING_STALE_GENERATION);
    // A new generation is reset only while both sides are quiesced.
    // Clear slot publication markers as part of that coordinated reset.
    for (auto& slot : slots) {
        slot = {};
    }
    assert(Mbox2PlaybackRingWrite(&region, slots, &a, 4) == MBOX2_PLAYBACK_RING_OK);
    assert(Mbox2PlaybackRingRead(&region, slots, 100, 4, &out) ==
           MBOX2_PLAYBACK_RING_OK);
    assert(out.samples[0] == 0.1f);

    // A slot sequence near UINT64_MAX must fail closed instead of wrapping.
    const uint64_t near_wrap = UINT64_MAX - UINT64_C(1);
    __atomic_store_n(&slots[1].sequence, near_wrap, __ATOMIC_SEQ_CST);
    const auto near_wrap_frame = frame(105, 0.7f, -0.7f);
    assert(Mbox2PlaybackRingWrite(&region, slots, &near_wrap_frame, 4) ==
           MBOX2_PLAYBACK_RING_SEQUENCE_EXHAUSTED);
    assert(__atomic_load_n(&slots[1].sequence, __ATOMIC_SEQ_CST) == near_wrap);

    // Model Core Audio's measured per-client WriteMix interleaving: sample-time
    // ranges from separate clients arrive in non-monotonic call order. The ring
    // must place each callback at its absolute sample time, not append by arrival.
    Mbox2TransportRegion interleaved_region{};
    Mbox2PlaybackSlot interleaved_slots[8]{};
    interleaved_region.playback_capacity_frames = 8;
    Mbox2AtomicStoreRelease(&interleaved_region.generation, 5);

    const auto client_a_100 = frame(100, 1.0f, -1.0f);
    const auto client_b_200 = frame(200, 2.0f, -2.0f);
    const auto client_a_101 = frame(101, 1.1f, -1.1f);
    const auto client_b_201 = frame(201, 2.1f, -2.1f);
    const auto client_a_102 = frame(102, 1.2f, -1.2f);
    const auto client_a_103 = frame(103, 1.3f, -1.3f);
    assert(Mbox2PlaybackRingWrite(&interleaved_region, interleaved_slots,
                                  &client_a_100, 5) == MBOX2_PLAYBACK_RING_OK);
    assert(Mbox2PlaybackRingWrite(&interleaved_region, interleaved_slots,
                                  &client_b_200, 5) == MBOX2_PLAYBACK_RING_OK);
    assert(Mbox2PlaybackRingWrite(&interleaved_region, interleaved_slots,
                                  &client_a_101, 5) == MBOX2_PLAYBACK_RING_OK);
    assert(Mbox2PlaybackRingWrite(&interleaved_region, interleaved_slots,
                                  &client_b_201, 5) == MBOX2_PLAYBACK_RING_OK);
    assert(Mbox2PlaybackRingWrite(&interleaved_region, interleaved_slots,
                                  &client_a_102, 5) == MBOX2_PLAYBACK_RING_OK);
    assert(Mbox2PlaybackRingWrite(&interleaved_region, interleaved_slots,
                                  &client_a_103, 5) == MBOX2_PLAYBACK_RING_OK);

    // A later callback for an already-published absolute time replaces that
    // exact time; it must not shift or corrupt adjacent samples.
    const auto client_a_101_replacement = frame(101, 1.9f, -1.9f);
    assert(Mbox2PlaybackRingWrite(&interleaved_region, interleaved_slots,
                                  &client_a_101_replacement, 5) == MBOX2_PLAYBACK_RING_OK);
    const uint64_t expected_times[] = {100, 101, 102, 103, 200, 201};
    const float expected_left[] = {1.0f, 1.9f, 1.2f, 1.3f, 2.0f, 2.1f};
    for (size_t i = 0; i < 6; ++i) {
        assert(Mbox2PlaybackRingRead(&interleaved_region, interleaved_slots,
                                     expected_times[i], 5, &out) == MBOX2_PLAYBACK_RING_OK);
        assert(out.sample_time == expected_times[i]);
        assert(out.samples[0] == expected_left[i]);
        assert(out.samples[1] == -expected_left[i]);
    }

    return 0;
}
