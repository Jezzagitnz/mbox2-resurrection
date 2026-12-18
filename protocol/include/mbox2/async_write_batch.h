#pragma once

/*
 * Host-independent original-style AsyncWrite batch composer.
 *
 * A four-frame USB batch is paced from the latest 10.16 explicit-feedback
 * value. Each packet is filled from the absolute-sample-time packed S24_3BE
 * playback ring. Missing sample times become zero-filled packed silence.
 *
 * The output is ready to hand to the USB adapter as four independent
 * isochronous frame buffers. No float32 conversion or USB API is used here.
 */

#include "mbox2/feedback_10_14.h"
#include "mbox2/packed_s24_playback_ring.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define MBOX2_ASYNC_WRITE_MAX_PACKET_BYTES 294
#define MBOX2_ASYNC_WRITE_MAX_SAMPLE_FRAMES_PER_USB_FRAME 49

typedef struct Mbox2AsyncWritePacket {
    uint16_t sampleFrames;
    uint16_t requestBytes;
    uint8_t bytes[MBOX2_ASYNC_WRITE_MAX_PACKET_BYTES];
} Mbox2AsyncWritePacket;

typedef struct Mbox2AsyncWriteBatch {
    uint64_t firstSampleTime;
    uint64_t nextSampleTime;
    uint32_t missingSampleFrames;
    Mbox2AsyncWritePacket packets[MBOX2_ASYNC_WRITE_FRAMES_PER_LIST];
} Mbox2AsyncWriteBatch;

typedef enum Mbox2AsyncWriteComposeResult {
    MBOX2_ASYNC_WRITE_COMPOSE_OK = 0,
    MBOX2_ASYNC_WRITE_COMPOSE_INVALID = 1,
    MBOX2_ASYNC_WRITE_COMPOSE_UNSUPPORTED_ATOMICS = 2,
    MBOX2_ASYNC_WRITE_COMPOSE_INVALID_FEEDBACK = 3,
    MBOX2_ASYNC_WRITE_COMPOSE_RING_GENERATION = 4,
    MBOX2_ASYNC_WRITE_COMPOSE_RING_ERROR = 5,
    MBOX2_ASYNC_WRITE_COMPOSE_SAMPLE_TIME_OVERFLOW = 6
} Mbox2AsyncWriteComposeResult;

/*
 * Build the entire batch transactionally. The caller's fractional accumulator,
 * next sample time and output batch are changed only when all four packets
 * have been planned and filled successfully.
 */
static inline Mbox2AsyncWriteComposeResult
Mbox2AsyncWriteComposeBatch(
    uint32_t samplesPerUsbFrameQ16,
    uint32_t *fractionalAccumulator,
    Mbox2PackedPlaybackRingState *playbackRing,
    const Mbox2PackedPlaybackSlot *playbackSlots,
    uint64_t *nextSampleTime,
    uint64_t expectedGeneration,
    Mbox2AsyncWriteBatch *batch) {
    if (!fractionalAccumulator || !playbackRing || !playbackSlots ||
        !nextSampleTime || !batch) {
        return MBOX2_ASYNC_WRITE_COMPOSE_INVALID;
    }
    if (!Mbox2PackedPlaybackRingAtomicsAreLockFree()) {
        return MBOX2_ASYNC_WRITE_COMPOSE_UNSUPPORTED_ATOMICS;
    }

    uint32_t plannedAccumulator = *fractionalAccumulator;
    uint64_t plannedSampleTime = *nextSampleTime;
    Mbox2AsyncWriteFramePlan plan[MBOX2_ASYNC_WRITE_FRAMES_PER_LIST];
    if (!Mbox2AsyncWriteBuildFrameList(
            samplesPerUsbFrameQ16,
            &plannedAccumulator,
            MBOX2_PACKED_S24_STEREO_FRAME_BYTES,
            MBOX2_ASYNC_WRITE_MAX_PACKET_BYTES,
            plan)) {
        return MBOX2_ASYNC_WRITE_COMPOSE_INVALID_FEEDBACK;
    }

    Mbox2AsyncWriteBatch plannedBatch = {0};
    plannedBatch.firstSampleTime = plannedSampleTime;

    for (unsigned int packetIndex = 0;
         packetIndex < MBOX2_ASYNC_WRITE_FRAMES_PER_LIST;
         ++packetIndex) {
        const uint16_t sampleFrames = plan[packetIndex].sampleFrames;
        if (sampleFrames > MBOX2_ASYNC_WRITE_MAX_SAMPLE_FRAMES_PER_USB_FRAME ||
            plannedSampleTime > UINT64_MAX - sampleFrames) {
            return MBOX2_ASYNC_WRITE_COMPOSE_SAMPLE_TIME_OVERFLOW;
        }

        Mbox2PackedPlaybackFrame sampleFramesBuffer[
            MBOX2_ASYNC_WRITE_MAX_SAMPLE_FRAMES_PER_USB_FRAME] = {0};
        uint32_t missingFrames = 0;
        const Mbox2PackedPlaybackRingResult readResult =
            Mbox2PackedPlaybackRingReadBatch(
                playbackRing,
                playbackSlots,
                plannedSampleTime,
                sampleFrames,
                expectedGeneration,
                sampleFramesBuffer,
                &missingFrames);

        if (readResult == MBOX2_PACKED_PLAYBACK_RING_STALE_GENERATION) {
            return MBOX2_ASYNC_WRITE_COMPOSE_RING_GENERATION;
        }
        if (readResult != MBOX2_PACKED_PLAYBACK_RING_OK) {
            return MBOX2_ASYNC_WRITE_COMPOSE_RING_ERROR;
        }

        Mbox2AsyncWritePacket *packet =
            &plannedBatch.packets[packetIndex];
        packet->sampleFrames = sampleFrames;
        packet->requestBytes = plan[packetIndex].requestBytes;
        if (packet->requestBytes !=
            sampleFrames * MBOX2_PACKED_S24_STEREO_FRAME_BYTES) {
            return MBOX2_ASYNC_WRITE_COMPOSE_INVALID;
        }

        for (uint16_t frameIndex = 0; frameIndex < sampleFrames; ++frameIndex) {
            const uint32_t byteOffset =
                (uint32_t)frameIndex * MBOX2_PACKED_S24_STEREO_FRAME_BYTES;
            memcpy(packet->bytes + byteOffset,
                   sampleFramesBuffer[frameIndex].samples.bytes,
                   MBOX2_PACKED_S24_STEREO_FRAME_BYTES);
        }

        plannedBatch.missingSampleFrames += missingFrames;
        plannedSampleTime += sampleFrames;
    }

    plannedBatch.nextSampleTime = plannedSampleTime;
    *batch = plannedBatch;
    *fractionalAccumulator = plannedAccumulator;
    *nextSampleTime = plannedSampleTime;
    return MBOX2_ASYNC_WRITE_COMPOSE_OK;
}
