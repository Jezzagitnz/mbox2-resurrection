#pragma once

/*
 * Full-speed USB Audio Class 1.0 explicit feedback decoder.
 *
 * The endpoint transfers a three-byte little-endian 10.14 value in units of
 * audio sample frames per 1 ms USB frame. The original Mbox 2 driver shifts
 * that value left by two to use a 10.16 representation for AsyncWrite.
 */

#include <stdbool.h>
#include <stdint.h>

#define MBOX2_FEEDBACK_Q16_ONE UINT32_C(0x00010000)
#define MBOX2_FEEDBACK_Q16_MIN (UINT32_C(8) << 16)
#define MBOX2_FEEDBACK_Q16_MAX (UINT32_C(48) << 16)

static inline uint32_t
Mbox2Feedback10_14ToQ16(const uint8_t bytes[3]) {
    const uint32_t raw =
        (uint32_t)bytes[0] |
        ((uint32_t)bytes[1] << 8) |
        ((uint32_t)bytes[2] << 16);

    return (raw << 2) & UINT32_C(0x03FFFFFC);
}

static inline bool
Mbox2FeedbackQ16IsSupportedRate(uint32_t samplesPerUsbFrameQ16) {
    return samplesPerUsbFrameQ16 >= MBOX2_FEEDBACK_Q16_MIN &&
           samplesPerUsbFrameQ16 <= MBOX2_FEEDBACK_Q16_MAX;
}

/*
 * Convert one feedback value into the number of sample frames to schedule
 * for the next 1 ms full-speed USB frame. The caller owns the fractional
 * accumulator and should preserve it across successive frames.
 */
static inline bool
Mbox2FeedbackNextSampleFrames(uint32_t samplesPerUsbFrameQ16,
                              uint32_t *fractionalAccumulator,
                              uint16_t *sampleFrames) {
    if (!fractionalAccumulator || !sampleFrames ||
        !Mbox2FeedbackQ16IsSupportedRate(samplesPerUsbFrameQ16)) {
        return false;
    }

    uint32_t whole = samplesPerUsbFrameQ16 >> 16;
    uint32_t fractional = samplesPerUsbFrameQ16 & UINT32_C(0xFFFF);
    uint32_t accumulated = *fractionalAccumulator + fractional;

    if (accumulated >= MBOX2_FEEDBACK_Q16_ONE) {
        ++whole;
        accumulated -= MBOX2_FEEDBACK_Q16_ONE;
    }

    *fractionalAccumulator = accumulated;
    *sampleFrames = (uint16_t)whole;
    return true;
}
