#include "mbox2/playback_ring.h"

#include <atomic>
#include <cassert>
#include <cstdint>
#include <thread>

int main() {
    constexpr uint32_t capacity = 64;
    constexpr uint64_t total = 250000;

    Mbox2TransportRegion region{};
    Mbox2PlaybackSlot slots[capacity]{};
    region.playback_capacity_frames = capacity;
    Mbox2AtomicStoreRelease(&region.generation, 19);

    std::atomic<bool> writer_done{false};
    std::atomic<uint64_t> valid_reads{0};

    // Prove the reader can validate a published slot before the concurrent
    // phase. The stress phase below must not depend on OS thread scheduling
    // to produce at least one successful read.
    Mbox2PlaybackFrame initial{};
    initial.sample_time = 0;
    initial.samples[0] = 1.0f;
    initial.samples[1] = -1.0f;
    assert(Mbox2PlaybackRingWrite(&region, slots, &initial, 19) ==
           MBOX2_PLAYBACK_RING_OK);
    Mbox2PlaybackFrame initial_read{};
    assert(Mbox2PlaybackRingRead(&region, slots, 0, 19, &initial_read) ==
           MBOX2_PLAYBACK_RING_OK);
    assert(initial_read.sample_time == 0);
    assert(initial_read.samples[0] == 1.0f);
    assert(initial_read.samples[1] == -1.0f);
    valid_reads.fetch_add(1, std::memory_order_relaxed);

    std::thread writer([&] {
        for (uint64_t sample_time = 1; sample_time <= total; ++sample_time) {
            Mbox2PlaybackFrame frame{};
            frame.sample_time = sample_time;
            const float value = static_cast<float>(sample_time % 100000 + 1);
            frame.samples[0] = value;
            frame.samples[1] = -value;
            assert(Mbox2PlaybackRingWrite(&region, slots, &frame, 19) ==
                   MBOX2_PLAYBACK_RING_OK);
        }
        writer_done.store(true, std::memory_order_release);
    });

    std::thread reader([&] {
        for (uint64_t requested = 1; requested <= total; ++requested) {
            Mbox2PlaybackFrame frame{};
            const auto result =
                Mbox2PlaybackRingRead(&region, slots, requested, 19, &frame);
            assert(result == MBOX2_PLAYBACK_RING_OK ||
                   result == MBOX2_PLAYBACK_RING_MISSING);
            if (result == MBOX2_PLAYBACK_RING_OK) {
                const float expected =
                    static_cast<float>(requested % 100000 + 1);
                assert(frame.sample_time == requested);
                assert(frame.samples[0] == expected);
                assert(frame.samples[1] == -expected);
                valid_reads.fetch_add(1, std::memory_order_relaxed);
            }
        }
    });

    writer.join();
    reader.join();
    assert(writer_done.load(std::memory_order_acquire));
    assert(valid_reads.load(std::memory_order_relaxed) > 0);
    return 0;
}
