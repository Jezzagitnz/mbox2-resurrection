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
/* Broad sanity envelope around the descriptor's 8–48 kHz range. The
 * asynchronous device clock can drift around nominal; 48.5 frames/ms still
 * fits the original 294-byte sample-aligned payload (49 stereo S24 frames).
 * The descriptor advertises 296 bytes, rounded down by the original driver.
 */
#define MBOX2_FEEDBACK_Q16_MIN ((UINT32_C(79) << 16) / 10) /* 7.9 */
#define MBOX2_FEEDBACK_Q16_MAX (UINT32_C(97) << 15)       /* 48.5 */

static inline uint32_t
Mbox2Feedback10_14ToQ16(const uint8_t bytes[3]) {
    if (!bytes) {
        return 0;
    }

    const uint32_t raw =
        (uint32_t)bytes[0] |
        ((uint32_t)bytes[1] << 8) |
        ((uint32_t)bytes[2] << 16);

    return (raw << 2) & UINT32_C(0x03FFFFFC);
}

static inline bool
Mbox2FeedbackQ16IsPlausibleRate(uint32_t samplesPerUsbFrameQ16) {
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
        *fractionalAccumulator >= MBOX2_FEEDBACK_Q16_ONE ||
        !Mbox2FeedbackQ16IsPlausibleRate(samplesPerUsbFrameQ16)) {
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

#define MBOX2_ASYNC_WRITE_FRAMES_PER_LIST 4

typedef struct Mbox2AsyncWriteFramePlan {
    uint16_t sampleFrames;
    uint16_t requestBytes;
} Mbox2AsyncWriteFramePlan;

/*
 * Build one original-style four-frame AsyncWrite batch from the latest
 * feedback value. Accumulator changes are committed only if the whole batch
 * is valid, so a rejected packet plan cannot partially advance playback time.
 */
static inline bool
Mbox2AsyncWriteBuildFrameList(uint32_t samplesPerUsbFrameQ16,
                              uint32_t *fractionalAccumulator,
                              uint16_t bytesPerSampleFrame,
                              uint16_t endpointMaximumPacketBytes,
                              Mbox2AsyncWriteFramePlan frames[
                                  MBOX2_ASYNC_WRITE_FRAMES_PER_LIST]) {
    if (!fractionalAccumulator || !frames || bytesPerSampleFrame == 0) {
        return false;
    }

    uint32_t nextAccumulator = *fractionalAccumulator;
    Mbox2AsyncWriteFramePlan planned[MBOX2_ASYNC_WRITE_FRAMES_PER_LIST];

    for (unsigned int i = 0; i < MBOX2_ASYNC_WRITE_FRAMES_PER_LIST; ++i) {
        uint16_t sampleFrames = 0;
        if (!Mbox2FeedbackNextSampleFrames(
                samplesPerUsbFrameQ16, &nextAccumulator, &sampleFrames)) {
            return false;
        }

        const uint32_t requestBytes =
            (uint32_t)sampleFrames * bytesPerSampleFrame;
        if (requestBytes > endpointMaximumPacketBytes ||
            requestBytes > UINT16_MAX) {
            return false;
        }

        planned[i].sampleFrames = sampleFrames;
        planned[i].requestBytes = (uint16_t)requestBytes;
    }

    for (unsigned int i = 0; i < MBOX2_ASYNC_WRITE_FRAMES_PER_LIST; ++i) {
        frames[i] = planned[i];
    }
    *fractionalAccumulator = nextAccumulator;
    return true;
}
