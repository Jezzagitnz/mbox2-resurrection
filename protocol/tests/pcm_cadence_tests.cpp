#include "mbox2/pcm_cadence.h"

#include <cassert>
#include <cstdint>

int main() {
    Mbox2PcmCadence cadence{};
    Mbox2PcmCadenceResult result{};

    // 44.1 kHz, stereo, packed 24-bit is a generic arithmetic test profile.
    // It is not an assertion that the Mbox endpoint accepts this profile.
    assert(mbox2_pcm_cadence_init(&cadence, 44100, 1000, 2, 3, 400) ==
           MBOX2_PCM_CADENCE_OK);

    std::uint32_t total_frames = 0;
    std::uint32_t total_bytes = 0;
    std::uint32_t packets_264 = 0;
    std::uint32_t packets_270 = 0;
    for (std::uint32_t i = 0; i < 1000; ++i) {
        assert(mbox2_pcm_cadence_next(&cadence, &result) ==
               MBOX2_PCM_CADENCE_OK);
        total_frames += result.sample_frames;
        total_bytes += result.payload_bytes;
        if (result.payload_bytes == 264) ++packets_264;
        if (result.payload_bytes == 270) ++packets_270;
        assert(result.payload_bytes == result.sample_frames * 6);
    }
    assert(total_frames == 44100);
    assert(total_bytes == 264600);
    assert(packets_264 + packets_270 == 1000);
    assert(packets_264 == 900);
    assert(packets_270 == 100);

    // 48 kHz yields a fixed 48 sample frames per 1 ms interval.
    assert(mbox2_pcm_cadence_init(&cadence, 48000, 1000, 2, 3, 400) ==
           MBOX2_PCM_CADENCE_OK);
    for (std::uint32_t i = 0; i < 100; ++i) {
        assert(mbox2_pcm_cadence_next(&cadence, &result) ==
               MBOX2_PCM_CADENCE_OK);
        assert(result.sample_frames == 48);
        assert(result.payload_bytes == 288);
    }

    // Capacity failure must not consume the fractional phase.
    assert(mbox2_pcm_cadence_init(&cadence, 44100, 1000, 2, 3, 264) ==
           MBOX2_PCM_CADENCE_OK);
    for (std::uint32_t i = 0; i < 9; ++i) {
        assert(mbox2_pcm_cadence_next(&cadence, &result) ==
               MBOX2_PCM_CADENCE_OK);
    }
    const std::uint64_t phase_before = cadence.phase_numerator;
    assert(mbox2_pcm_cadence_next(&cadence, &result) ==
           MBOX2_PCM_CADENCE_CAPACITY_EXCEEDED);
    assert(cadence.phase_numerator == phase_before);

    assert(mbox2_pcm_cadence_init(nullptr, 48000, 1000, 2, 3, 400) ==
           MBOX2_PCM_CADENCE_INVALID_ARGUMENT);
    assert(mbox2_pcm_cadence_init(&cadence, 0, 1000, 2, 3, 400) ==
           MBOX2_PCM_CADENCE_INVALID_ARGUMENT);
    assert(mbox2_pcm_cadence_init(&cadence, 48000, 0, 2, 3, 400) ==
           MBOX2_PCM_CADENCE_INVALID_ARGUMENT);
    assert(mbox2_pcm_cadence_init(&cadence, 48000, 1000, 2, 3, 0) ==
           MBOX2_PCM_CADENCE_INVALID_ARGUMENT);

    // Fractional cadence stays exact over a full second at 125 us intervals.
    // This is an arithmetic test, independent of any device endpoint.
    assert(mbox2_pcm_cadence_init(&cadence, 44100, 125, 4, 3, 100) ==
           MBOX2_PCM_CADENCE_OK);
    std::uint64_t frames_total = 0;
    for (std::uint32_t i = 1; i <= 8000; ++i) {
        assert(mbox2_pcm_cadence_next(&cadence, &result) ==
               MBOX2_PCM_CADENCE_OK);
        assert(result.sample_frames == 5 || result.sample_frames == 6);
        assert(result.payload_bytes == result.sample_frames * 12);
        frames_total += result.sample_frames;
        assert(frames_total == (std::uint64_t(i) * 44100 * 125) / 1000000);
    }
    assert(frames_total == 44100);
    assert(cadence.phase_numerator == 0);

    cadence.phase_numerator = MBOX2_PCM_CADENCE_DENOMINATOR;
    assert(mbox2_pcm_cadence_next(&cadence, &result) ==
           MBOX2_PCM_CADENCE_INVALID_ARGUMENT);
    assert(mbox2_pcm_cadence_next(nullptr, &result) ==
           MBOX2_PCM_CADENCE_INVALID_ARGUMENT);
    assert(mbox2_pcm_cadence_next(&cadence, nullptr) ==
           MBOX2_PCM_CADENCE_INVALID_ARGUMENT);

    // Check an hour of fractional cadence without accumulating drift.
    assert(mbox2_pcm_cadence_init(&cadence, 44100, 1000, 2, 3, 400) ==
           MBOX2_PCM_CADENCE_OK);
    std::uint64_t hour_frames = 0;
    for (std::uint32_t i = 0; i < 3600000; ++i) {
        assert(mbox2_pcm_cadence_next(&cadence, &result) ==
               MBOX2_PCM_CADENCE_OK);
        hour_frames += result.sample_frames;
    }
    assert(hour_frames == UINT64_C(44100) * 3600);
    assert(cadence.phase_numerator == 0);

    return 0;
}
