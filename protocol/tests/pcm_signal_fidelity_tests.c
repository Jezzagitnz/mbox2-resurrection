#include "mbox2/pcm_conversion.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#define SAMPLE_RATE 48000
#define SIGNAL_FRAMES (SAMPLE_RATE * 2)
#define PI 3.14159265358979323846

static int check_signal(void) {
    const double frequencies[4] = {997.0, 1733.0, 311.0, 0.0};
    double signal_energy = 0.0;
    double error_energy = 0.0;
    double max_error = 0.0;

    for (uint32_t frame = 0; frame < SIGNAL_FRAMES; ++frame) {
        Mbox2CaptureFrame input = {0};
        Mbox2CaptureFrame output = {0};
        Mbox2PackedS24QuadFrame packed = {0};
        double reference[4];
        for (uint32_t channel = 0; channel < 4; ++channel) {
            reference[channel] = frequencies[channel] == 0.0 ? 0.0 :
                0.75 * sin(2.0 * PI * frequencies[channel] * frame / SAMPLE_RATE);
            input.samples[channel] = (float)reference[channel];
        }
        Mbox2CaptureFrameToPackedS24Quad(&input, &packed);
        Mbox2PackedS24QuadToCaptureFrame(&packed, &output);
        for (uint32_t channel = 0; channel < 4; ++channel) {
            const double error = fabs((double)output.samples[channel] - reference[channel]);
            if (error > max_error) max_error = error;
            signal_energy += reference[channel] * reference[channel];
            error_energy += error * error;
            if (channel == 3 && output.samples[channel] != 0.0f) {
                fprintf(stderr, "Silent channel contains audio at frame %u\n", frame);
                return 1;
            }
        }
    }
    const double snr = 10.0 * log10(signal_energy / error_energy);
    printf("Synthetic capture: SNR %.2f dB, max error %.9g FS\n", snr, max_error);
    if (!isfinite(snr) || snr < 125.0 || max_error > 1.5 / 8388608.0) {
        fprintf(stderr, "PCM fidelity threshold exceeded\n");
        return 1;
    }
    return 0;
}

static int benchmark_conversion(void) {
    const uint32_t iterations = 10000000;
    Mbox2CaptureFrame input = {{0.125f, -0.25f, 0.5f, -0.75f}};
    Mbox2CaptureFrame output = {0};
    Mbox2PackedS24QuadFrame packed = {0};
    volatile double checksum = 0.0;
    const clock_t start = clock();
    if (start == (clock_t)-1) return 1;
    for (uint32_t i = 0; i < iterations; ++i) {
        input.samples[0] = (float)(i & 65535u) / 65536.0f;
        Mbox2CaptureFrameToPackedS24Quad(&input, &packed);
        Mbox2PackedS24QuadToCaptureFrame(&packed, &output);
        checksum += output.samples[0] + output.samples[3];
    }
    const clock_t end = clock();
    if (end == (clock_t)-1 || end <= start) return 1;
    const double seconds = (double)(end - start) / CLOCKS_PER_SEC;
    printf("PCM round trips: %u frames, %.3f CPU seconds, %.2f million frames/s, checksum %.3f\n",
           iterations, seconds, iterations / seconds / 1e6, checksum);
    return 0;
}

int main(int argc, char **argv) {
    if (argc == 2 && strcmp(argv[1], "--benchmark") == 0) return benchmark_conversion();
    if (argc != 1) return 2;
    return check_signal();
}
