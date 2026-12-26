#include "mbox2/pcm_level_meter.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "Failed at line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)

int main(void) {
    Mbox2PcmLevelMeter meter = {0};
    double rms = -1.0;
    CHECK(!mbox2_pcm_level_rms(&meter, &rms));
    CHECK(!mbox2_pcm_level_add(NULL, 0.0f));
    CHECK(!mbox2_pcm_level_rms(&meter, NULL));
    CHECK(mbox2_pcm_level_add(&meter, 0.0f));
    CHECK(mbox2_pcm_level_add(&meter, 0.5f));
    CHECK(mbox2_pcm_level_add(&meter, -0.5f));
    CHECK(mbox2_pcm_level_add(&meter, 1.0f));
    CHECK(mbox2_pcm_level_add(&meter, -1.25f));
    CHECK(mbox2_pcm_level_add(&meter, NAN));
    CHECK(mbox2_pcm_level_add(&meter, INFINITY));
    CHECK(mbox2_pcm_level_add(&meter, -INFINITY));
    CHECK(meter.samples == 8 && meter.finite_samples == 5);
    CHECK(meter.nonfinite_samples == 3 && meter.clipped_samples == 2);
    CHECK(meter.peak == 1.25);
    CHECK(mbox2_pcm_level_rms(&meter, &rms));
    CHECK(fabs(rms - sqrt(3.0625 / 5.0)) < 1e-12);

    Mbox2PcmLevelMeter silent = {0};
    for (uint32_t i = 0; i < 48000; ++i) CHECK(mbox2_pcm_level_add(&silent, 0));
    CHECK(mbox2_pcm_level_rms(&silent, &rms) && rms == 0.0);
    CHECK(silent.peak == 0.0 && silent.clipped_samples == 0);

    // An integer number of sine periods has RMS = amplitude / sqrt(2).
    Mbox2PcmLevelMeter tone = {0};
    for (uint32_t i = 0; i < 48000; ++i) {
        const float sample = (float)(0.5 * sin(2.0 * 3.14159265358979323846 *
                                               1000.0 * i / 48000.0));
        CHECK(mbox2_pcm_level_add(&tone, sample));
    }
    CHECK(mbox2_pcm_level_rms(&tone, &rms));
    CHECK(fabs(rms - 0.5 / sqrt(2.0)) < 1e-7);
    CHECK(fabs(tone.peak - 0.5) < 1e-7);
    CHECK(tone.clipped_samples == 0 && tone.nonfinite_samples == 0);

    Mbox2PcmLevelMeter exhausted = {0};
    exhausted.samples = UINT64_MAX;
    CHECK(!mbox2_pcm_level_add(&exhausted, 1.0f));
    CHECK(exhausted.samples == UINT64_MAX && exhausted.clipped_samples == 0);
    return 0;
}
