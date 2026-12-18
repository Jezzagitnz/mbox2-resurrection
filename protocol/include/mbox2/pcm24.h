#pragma once

/*
 * Mbox 2 packed signed 24-bit PCM helpers.
 *
 * The USB wire order established by the Mbox 2 source/descriptor research is
 * big-endian, three bytes per sample. These helpers are pure and have no
 * USB, CoreAudio, allocation, or device side effects.
 */
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MBOX2_PCM24_BYTES_PER_SAMPLE 3u
#define MBOX2_PCM24_MIN INT32_C(-8388608)
#define MBOX2_PCM24_MAX INT32_C(8388607)

/* Decode one big-endian packed 24-bit sample into a sign-extended int32_t. */
static inline bool
mbox2_pcm24_decode_be(const uint8_t bytes[MBOX2_PCM24_BYTES_PER_SAMPLE],
                      int32_t *sample) {
    uint32_t raw;
    if (bytes == 0 || sample == 0) {
        return false;
    }

    raw = ((uint32_t)bytes[0] << 16) |
          ((uint32_t)bytes[1] << 8) |
          (uint32_t)bytes[2];

    if ((raw & UINT32_C(0x00800000)) != 0) {
        *sample = (int32_t)(raw - UINT32_C(0x01000000));
    } else {
        *sample = (int32_t)raw;
    }
    return true;
}

/*
 * Encode an int32_t as packed big-endian 24-bit PCM.
 * Out-of-range values are rejected; this helper never silently clips or
 * wraps a sample. The caller chooses an explicit clipping policy if needed.
 */
static inline bool
mbox2_pcm24_encode_be(int32_t sample,
                      uint8_t bytes[MBOX2_PCM24_BYTES_PER_SAMPLE]) {
    uint32_t raw;
    if (bytes == 0 || sample < MBOX2_PCM24_MIN || sample > MBOX2_PCM24_MAX) {
        return false;
    }

    raw = (uint32_t)sample & UINT32_C(0x00FFFFFF);
    bytes[0] = (uint8_t)(raw >> 16);
    bytes[1] = (uint8_t)(raw >> 8);
    bytes[2] = (uint8_t)raw;
    return true;
}

#ifdef __cplusplus
} /* extern "C" */
#endif
