#pragma once

/*
 * Allocation-free PCM boundary conversion for the Mbox 2 USB/HAL path.
 *
 * The Mbox 2 wire format is packed signed S24_3BE. CoreAudio/shared transport
 * uses normalized float32. Capture converts S24BE -> float32; playback converts
 * float32 -> S24BE. No byte-order assumptions are delegated to the host CPU.
 */

#include "mbox2/packed_s24_3be.h"
#include "mbox2/packed_s24_frames.h"
#include "mbox2/packed_s24_playback_ring.h"
#include "mbox2/transport_abi.h"

#include <stdbool.h>
#include <stdint.h>

#define MBOX2_S24_3BE_FLOAT_SCALE 8388608.0

static inline float
Mbox2S24_3BEToFloat32(const uint8_t bytes[3]) {
    if (!bytes) {
        return 0.0f;
    }
    return (float)((double)Mbox2S24_3BEDecode(bytes) /
                   MBOX2_S24_3BE_FLOAT_SCALE);
}

/*
 * Convert normalized float32 to signed 24-bit PCM.
 * NaN becomes digital silence; infinities and out-of-range values saturate.
 * Finite in-range values round to nearest, with half values away from zero.
 */
static inline bool
Mbox2Float32ToS24_3BE(float sample, uint8_t bytes[3]) {
    if (!bytes) {
        return false;
    }

    if (sample != sample) {
        sample = 0.0f;
    }
    if (sample <= -1.0f) {
        return Mbox2S24_3BEEncode(MBOX2_S24_3BE_MIN, bytes);
    }
    if (sample >= 1.0f) {
        return Mbox2S24_3BEEncode(MBOX2_S24_3BE_MAX, bytes);
    }

    const double scaled = (double)sample * MBOX2_S24_3BE_FLOAT_SCALE;
    const int64_t rounded = scaled >= 0.0
        ? (int64_t)(scaled + 0.5)
        : (int64_t)(scaled - 0.5);

    int32_t quantized = (int32_t)rounded;
    if (quantized > MBOX2_S24_3BE_MAX) {
        quantized = MBOX2_S24_3BE_MAX;
    } else if (quantized < MBOX2_S24_3BE_MIN) {
        quantized = MBOX2_S24_3BE_MIN;
    }
    return Mbox2S24_3BEEncode(quantized, bytes);
}

/* Four capture channels are ordered: analogue L/R, then S/PDIF L/R. */
static inline void
Mbox2PackedS24QuadToCaptureFrame(const Mbox2PackedS24QuadFrame *packed,
                                 Mbox2CaptureFrame *capture) {
    if (!packed || !capture) {
        return;
    }
    for (uint32_t channel = 0; channel < 4; ++channel) {
        capture->samples[channel] =
            Mbox2S24_3BEToFloat32(
                &packed->bytes[channel * MBOX2_PACKED_S24_BYTES_PER_SAMPLE]);
    }
}

static inline void
Mbox2CaptureFrameToPackedS24Quad(const Mbox2CaptureFrame *capture,
                                 Mbox2PackedS24QuadFrame *packed) {
    if (!packed) {
        return;
    }
    for (uint32_t channel = 0; channel < 4; ++channel) {
        const float sample = capture ? capture->samples[channel] : 0.0f;
        (void)Mbox2Float32ToS24_3BE(
            sample,
            &packed->bytes[channel * MBOX2_PACKED_S24_BYTES_PER_SAMPLE]);
    }
}

static inline bool
Mbox2PlaybackFrameToPackedS24Stereo(const Mbox2PlaybackFrame *playback,
                                    Mbox2PackedPlaybackFrame *packed) {
    if (!playback || !packed) {
        return false;
    }
    packed->sample_time = playback->sample_time;
    return Mbox2Float32ToS24_3BE(
               playback->samples[0], &packed->samples.bytes[0]) &&
           Mbox2Float32ToS24_3BE(
               playback->samples[1], &packed->samples.bytes[3]);
}

static inline void
Mbox2PackedS24StereoToPlaybackFrame(const Mbox2PackedPlaybackFrame *packed,
                                    Mbox2PlaybackFrame *playback) {
    if (!packed || !playback) {
        return;
    }
    playback->sample_time = packed->sample_time;
    playback->samples[0] = Mbox2S24_3BEToFloat32(&packed->samples.bytes[0]);
    playback->samples[1] = Mbox2S24_3BEToFloat32(&packed->samples.bytes[3]);
}
