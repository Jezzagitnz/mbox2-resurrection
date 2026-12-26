#pragma once

/*
 * Packed signed 24-bit big-endian PCM helpers.
 *
 * The original Digidesign default alt-3 AsyncWrite/AdaptiveRead paths select
 * signed 24-bit big-endian conversion for EndianType=0. MboxDIY and the Linux
 * Mbox 2 alt-2 quirk independently use the same packed S24_3BE wire format.
 */

#include <stdbool.h>
#include <stdint.h>

#define MBOX2_S24_3BE_MIN INT32_C(-8388608)
#define MBOX2_S24_3BE_MAX INT32_C(8388607)

static inline int32_t
Mbox2S24_3BEDecode(const uint8_t bytes[3]) {
    const uint32_t raw =
        ((uint32_t)bytes[0] << 16) |
        ((uint32_t)bytes[1] << 8) |
        (uint32_t)bytes[2];

    if ((raw & UINT32_C(0x00800000)) != 0) {
        return (int32_t)raw - INT32_C(0x01000000);
    }
    return (int32_t)raw;
}

/*
 * Encode one signed 24-bit sample. Values outside the representable range
 * are rejected rather than silently clipped; clipping policy belongs to the
 * audio boundary, not the byte codec.
 */
static inline bool
Mbox2S24_3BEEncode(int32_t sample, uint8_t bytes[3]) {
    if (!bytes || sample < MBOX2_S24_3BE_MIN || sample > MBOX2_S24_3BE_MAX) {
        return false;
    }

    const uint32_t raw = (uint32_t)sample & UINT32_C(0x00FFFFFF);
    bytes[0] = (uint8_t)(raw >> 16);
    bytes[1] = (uint8_t)(raw >> 8);
    bytes[2] = (uint8_t)raw;
    return true;
}
