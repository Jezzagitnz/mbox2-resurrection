#include "mbox2/capture_ring.h"
#include "mbox2/pcm_cadence.h"

#include <array>
#include <cstdint>
#include <cstdio>

static int run(uint32_t rate) {
    constexpr uint32_t capacity = 1024;
    constexpr uint64_t generation = 1;
    constexpr uint32_t block = 128;
    Mbox2TransportRegion region{};
    std::array<Mbox2CaptureFrame, capacity> slots{};
    region.capture_capacity_frames = capacity;
    Mbox2AtomicStoreRelease(&region.generation, generation);
    Mbox2PcmCadence cadence{};
    if (mbox2_pcm_cadence_init(&cadence, rate, 1000, 4, 3, 4096) !=
        MBOX2_PCM_CADENCE_OK) return 1;

    uint64_t produced = 0, consumed = 0;
    for (uint32_t ms = 0; ms < 10000; ++ms) {
        Mbox2PcmCadenceResult packet{};
        if (mbox2_pcm_cadence_next(&cadence, &packet) != MBOX2_PCM_CADENCE_OK) return 1;
        for (uint32_t i = 0; i < packet.sample_frames; ++i) {
            Mbox2CaptureFrame frame{};
            frame.samples[0] = static_cast<float>(produced);
            frame.samples[1] = -static_cast<float>(produced);
            if (Mbox2CaptureRingPush(&region, slots.data(), &frame, generation) !=
                MBOX2_CAPTURE_RING_OK) return 1;
            ++produced;
        }
        // Start after 256 frames of prefill. Simulate an occasional delayed
        // consumer wakeup, then drain complete blocks on the next wakeup.
        if (produced < 256 || ms % 17 == 0) continue;
        while (produced - consumed >= block + 128) {
            for (uint32_t i = 0; i < block; ++i) {
                Mbox2CaptureFrame frame{};
                if (Mbox2CaptureRingPop(&region, slots.data(), &frame, generation) !=
                    MBOX2_CAPTURE_RING_OK) return 1;
                if (frame.samples[0] != static_cast<float>(consumed) ||
                    frame.samples[1] != -static_cast<float>(consumed)) return 1;
                ++consumed;
            }
        }
    }
    if (produced != uint64_t(rate) * 10 || produced - consumed >= capacity ||
        Mbox2AtomicLoadAcquire(&region.capture_overrun_events) != 0 ||
        Mbox2AtomicLoadAcquire(&region.capture_underrun_events) != 0) return 1;
    std::printf("%u Hz: %llu produced, %llu consumed, %llu retained\n", rate,
                (unsigned long long)produced, (unsigned long long)consumed,
                (unsigned long long)(produced - consumed));
    return 0;
}

int main() {
    return run(44100) || run(48000);
}
