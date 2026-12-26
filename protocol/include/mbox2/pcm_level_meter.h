#pragma once

#include <math.h>
#include <stdbool.h>
#include <stdint.h>

// Per-channel statistics for offline or non-real-time PCM diagnostics.
// Initialize with {0}. Non-finite samples are counted and excluded from RMS.
typedef struct Mbox2PcmLevelMeter {
    uint64_t samples;
    uint64_t finite_samples;
    uint64_t nonfinite_samples;
    uint64_t clipped_samples;
    double peak;
    double sum_squares;
} Mbox2PcmLevelMeter;

static inline bool
mbox2_pcm_level_add(Mbox2PcmLevelMeter *meter, float sample) {
    if (!meter || meter->samples == UINT64_MAX) return false;
    ++meter->samples;
    if (!isfinite(sample)) {
        ++meter->nonfinite_samples;
        return true;
    }
    const double value = (double)sample;
    const double magnitude = fabs(value);
    ++meter->finite_samples;
    if (magnitude >= 1.0) ++meter->clipped_samples;
    if (magnitude > meter->peak) meter->peak = magnitude;
    meter->sum_squares += value * value;
    return true;
}

// A channel with no finite samples has no measurable RMS.
static inline bool
mbox2_pcm_level_rms(const Mbox2PcmLevelMeter *meter, double *rms) {
    if (!meter || !rms || meter->finite_samples == 0) return false;
    *rms = sqrt(meter->sum_squares / (double)meter->finite_samples);
    return true;
}
