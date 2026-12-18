#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Generic, side-effect-free PCM payload cadence planner.
//
// All profile values are supplied by a caller after validating the actual
// endpoint/format configuration. This helper contains no Mbox endpoint,
// channel-count, packet-size, interval, or transfer-class assumptions.
typedef struct Mbox2PcmCadence {
    uint32_t sample_rate_hz;
    uint32_t interval_microseconds;
    uint32_t channels;
    uint32_t bytes_per_sample;
    uint32_t max_payload_bytes;
    uint64_t phase_numerator;
} Mbox2PcmCadence;

typedef enum Mbox2PcmCadenceStatus {
    MBOX2_PCM_CADENCE_OK = 0,
    MBOX2_PCM_CADENCE_INVALID_ARGUMENT = 1,
    MBOX2_PCM_CADENCE_CAPACITY_EXCEEDED = 2
} Mbox2PcmCadenceStatus;

typedef struct Mbox2PcmCadenceResult {
    uint32_t sample_frames;
    uint32_t payload_bytes;
} Mbox2PcmCadenceResult;

// denominator for sample_rate_hz * interval_microseconds.
#define MBOX2_PCM_CADENCE_DENOMINATOR UINT64_C(1000000)

// Initializes a cadence accumulator. The interval is an explicit input;
// callers must derive it from the validated USB endpoint profile.
static inline Mbox2PcmCadenceStatus
mbox2_pcm_cadence_init(Mbox2PcmCadence *state,
                       uint32_t sample_rate_hz,
                       uint32_t interval_microseconds,
                       uint32_t channels,
                       uint32_t bytes_per_sample,
                       uint32_t max_payload_bytes) {
    uint64_t bytes_per_frame;
    if (state == 0 || sample_rate_hz == 0 || interval_microseconds == 0 ||
        channels == 0 || bytes_per_sample == 0 || max_payload_bytes == 0) {
        return MBOX2_PCM_CADENCE_INVALID_ARGUMENT;
    }

    bytes_per_frame = (uint64_t)channels * (uint64_t)bytes_per_sample;
    if (bytes_per_frame > UINT32_MAX ||
        bytes_per_frame > max_payload_bytes) {
        return MBOX2_PCM_CADENCE_CAPACITY_EXCEEDED;
    }

    state->sample_rate_hz = sample_rate_hz;
    state->interval_microseconds = interval_microseconds;
    state->channels = channels;
    state->bytes_per_sample = bytes_per_sample;
    state->max_payload_bytes = max_payload_bytes;
    state->phase_numerator = 0;
    return MBOX2_PCM_CADENCE_OK;
}

// Advances one service interval using rational accumulation. On capacity
// failure, state is unchanged so a caller cannot silently lose cadence phase.
static inline Mbox2PcmCadenceStatus
mbox2_pcm_cadence_next(Mbox2PcmCadence *state,
                       Mbox2PcmCadenceResult *result) {
    uint64_t increment;
    uint64_t accumulated;
    uint64_t sample_frames;
    uint64_t bytes_per_frame;
    uint64_t payload_bytes;

    if (state == 0 || result == 0 || state->sample_rate_hz == 0 ||
        state->interval_microseconds == 0 || state->channels == 0 ||
        state->bytes_per_sample == 0 || state->max_payload_bytes == 0 ||
        state->phase_numerator >= MBOX2_PCM_CADENCE_DENOMINATOR) {
        return MBOX2_PCM_CADENCE_INVALID_ARGUMENT;
    }

    increment = (uint64_t)state->sample_rate_hz *
                (uint64_t)state->interval_microseconds;
    accumulated = state->phase_numerator + increment;
    sample_frames = accumulated / MBOX2_PCM_CADENCE_DENOMINATOR;
    bytes_per_frame = (uint64_t)state->channels *
                      (uint64_t)state->bytes_per_sample;
    if (sample_frames > UINT32_MAX ||
        (sample_frames != 0 &&
         bytes_per_frame > UINT64_MAX / sample_frames)) {
        return MBOX2_PCM_CADENCE_CAPACITY_EXCEEDED;
    }

    payload_bytes = sample_frames * bytes_per_frame;
    if (payload_bytes > state->max_payload_bytes ||
        payload_bytes > UINT32_MAX) {
        return MBOX2_PCM_CADENCE_CAPACITY_EXCEEDED;
    }

    state->phase_numerator = accumulated % MBOX2_PCM_CADENCE_DENOMINATOR;
    result->sample_frames = (uint32_t)sample_frames;
    result->payload_bytes = (uint32_t)payload_bytes;
    return MBOX2_PCM_CADENCE_OK;
}

#ifdef __cplusplus
} // extern "C"
#endif
