#include "mbox2/capture_ring.h"

#include <atomic>
#include <cassert>
#include <cstdint>
#include <thread>

int main() {
    constexpr uint32_t capacity = 64;
    constexpr uint64_t total = 250000;

    Mbox2TransportRegion region{};
    Mbox2CaptureFrame slots[capacity]{};
    region.capture_capacity_frames = capacity;
    Mbox2AtomicStoreRelease(&region.generation, 11);

    std::atomic<bool> producer_done{false};
    std::atomic<uint64_t> consumed{0};

    std::thread producer([&] {
        for (uint64_t sequence = 1; sequence <= total; ++sequence) {
            Mbox2CaptureFrame frame{};
            frame.samples[0] = static_cast<float>(sequence);
            frame.samples[1] = -static_cast<float>(sequence);
            Mbox2CaptureRingResult result;
            do {
                result = Mbox2CaptureRingPush(&region, slots, &frame, 11);
                if (result == MBOX2_CAPTURE_RING_FULL) {
                    std::this_thread::yield();
                }
            } while (result == MBOX2_CAPTURE_RING_FULL);
            assert(result == MBOX2_CAPTURE_RING_OK);
        }
        producer_done.store(true, std::memory_order_release);
    });

    std::thread consumer([&] {
        uint64_t expected = 1;
        while (expected <= total) {
            Mbox2CaptureFrame frame{};
            const auto result = Mbox2CaptureRingPop(&region, slots, &frame, 11);
            if (result == MBOX2_CAPTURE_RING_EMPTY) {
                if (producer_done.load(std::memory_order_acquire)) {
                    std::this_thread::yield();
                }
                continue;
            }
            assert(result == MBOX2_CAPTURE_RING_OK);
            assert(frame.samples[0] == static_cast<float>(expected));
            assert(frame.samples[1] == -static_cast<float>(expected));
            ++expected;
            consumed.store(expected - 1, std::memory_order_relaxed);
        }
    });

    producer.join();
    consumer.join();
    assert(consumed.load(std::memory_order_relaxed) == total);
    assert(Mbox2AtomicLoadAcquire(&region.capture_write_frame) == total);
    assert(Mbox2AtomicLoadAcquire(&region.capture_read_frame) == total);
    return 0;
}
