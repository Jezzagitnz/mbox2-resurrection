#include "mbox2/capture_ring.h"
#include "mbox2/playback_ring.h"
#include "mbox2/pcm_cadence.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <vector>

int main() {
    constexpr uint32_t capacity = 1024;
    constexpr uint64_t iterations = 1000000;
    constexpr unsigned repeats = 5;
    std::vector<double> capture_times, playback_times;
    double checksum = 0.0;
    for (unsigned repeat = 0; repeat < repeats; ++repeat) {
        Mbox2TransportRegion region{};
        std::array<Mbox2CaptureFrame, capacity> capture{};
        std::array<Mbox2PlaybackSlot, capacity> playback{};
        region.capture_capacity_frames = capacity;
        region.playback_capacity_frames = capacity;
        Mbox2AtomicStoreRelease(&region.generation, 1);
        Mbox2CaptureFrame input{{0.25f, -0.5f, 0.125f, 0.0f}}, output{};
        Mbox2PlaybackFrame stereo{}, received{};
        stereo.samples[0] = 0.25f;
        stereo.samples[1] = -0.5f;
        using Clock = std::chrono::steady_clock;
        auto start = Clock::now();
        for (uint64_t i = 0; i < iterations; ++i) {
            if (Mbox2CaptureRingPush(&region, capture.data(), &input, 1) != MBOX2_CAPTURE_RING_OK ||
                Mbox2CaptureRingPop(&region, capture.data(), &output, 1) != MBOX2_CAPTURE_RING_OK) return 1;
            checksum += output.samples[0];
        }
        auto end = Clock::now();
        capture_times.push_back(std::chrono::duration<double, std::nano>(end - start).count() / iterations);
        start = Clock::now();
        for (uint64_t i = 1; i <= iterations; ++i) {
            stereo.sample_time = i;
            if (Mbox2PlaybackRingWrite(&region, playback.data(), &stereo, 1) != MBOX2_PLAYBACK_RING_OK ||
                Mbox2PlaybackRingRead(&region, playback.data(), i, 1, &received) != MBOX2_PLAYBACK_RING_OK) return 1;
            checksum += received.samples[0];
        }
        end = Clock::now();
        playback_times.push_back(std::chrono::duration<double, std::nano>(end - start).count() / iterations);
    }
    std::sort(capture_times.begin(), capture_times.end());
    std::sort(playback_times.begin(), playback_times.end());
    std::printf("Median of %u runs, %llu frames/run, single thread\n", repeats, (unsigned long long)iterations);
    std::printf("Capture push+pop %.2f ns/frame; playback write+read %.2f ns/frame; checksum %.0f\n",
                capture_times[repeats / 2], playback_times[repeats / 2], checksum);
    for (uint32_t rate : {44100u, 48000u}) {
        for (uint32_t frames : {64u, 128u, 256u, 512u}) {
            std::printf("%u Hz, %u frames: %.3f ms nominal buffer duration\n",
                        rate, frames, 1000.0 * frames / rate);
        }
    }
    return 0;
}
