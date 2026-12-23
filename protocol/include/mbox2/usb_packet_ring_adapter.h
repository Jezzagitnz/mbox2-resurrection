#pragma once

/*
 * USB isochronous completion adapters for the packed-S24 engine rings.
 *
 * Call these from the serialized USB engine worker after the IOUSBHost
 * completion callback has copied its metadata and payload. Never call them
 * from the CoreAudio real-time callback.
 */

#include "mbox2/packed_s24_capture_pair.h"
#include "mbox2/packed_s24_playback_ring.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define MBOX2_ADAPTIVE_READ_COMPLETION_FRAME_COUNT 2
#define MBOX2_USB_PACKET_MAX_SAMPLE_FRAMES 49

typedef struct Mbox2AdaptiveReadCompletedFrame {
    uint32_t offset;
    uint16_t requested_bytes;
    uint16_t transferred_bytes;
    uint16_t expected_sample_frames;
    uint16_t reserved;
    uint32_t status;
} Mbox2AdaptiveReadCompletedFrame;

typedef struct Mbox2AdaptiveReadCaptureCompletion {
    uint64_t generation;
    uint32_t transfer_status;
    uint32_t payload_bytes;
    Mbox2AdaptiveReadCompletedFrame frames[
        MBOX2_ADAPTIVE_READ_COMPLETION_FRAME_COUNT];
} Mbox2AdaptiveReadCaptureCompletion;

typedef enum Mbox2USBRingAdapterResult {
    MBOX2_USB_RING_ADAPTER_OK = 0,
    MBOX2_USB_RING_ADAPTER_PARTIAL = 1,
    MBOX2_USB_RING_ADAPTER_INVALID = 2,
    MBOX2_USB_RING_ADAPTER_STALE_GENERATION = 3,
    MBOX2_USB_RING_ADAPTER_CAPTURE_FULL = 4,
    MBOX2_USB_RING_ADAPTER_TRANSFER_FAILED = 5,
    MBOX2_USB_RING_ADAPTER_COUNTER_EXHAUSTED = 6,
    MBOX2_USB_RING_ADAPTER_STALE_SAMPLE = 7
} Mbox2USBRingAdapterResult;

/*
 * Copy one completed two-frame AdaptiveRead request into either interface-4
 * or interface-5's packed capture ring. A short packet or per-frame error
 * preserves the requested sample timeline by zero-filling missing data.
 *
 * All frame bounds and the total ring capacity are checked before the first
 * write, so malformed completions or a full ring cannot partially commit a
 * request. The two capture interfaces still have independent completions;
 * Mbox2PackedCapturePairReadyFrames only exposes the common sample range.
 */
static inline Mbox2USBRingAdapterResult
Mbox2AdaptiveReadCompletionPushCaptureRing(
    Mbox2PackedCapturePairState *pair,
    Mbox2PackedCaptureRingState *ring,
    Mbox2PackedS24StereoFrame *slots,
    const Mbox2AdaptiveReadCaptureCompletion *completion,
    const uint8_t *payload,
    uint32_t payload_capacity,
    uint64_t expected_generation,
    uint32_t *zero_filled_sample_frames) {
    if (!pair || !ring || !slots || !completion ||
        !zero_filled_sample_frames ||
        (!payload && completion->payload_bytes != 0) ||
        completion->payload_bytes > payload_capacity ||
        !Mbox2PackedCaptureCapacityIsValid(pair->capacity_frames)) {
        return MBOX2_USB_RING_ADAPTER_INVALID;
    }
    *zero_filled_sample_frames = 0;

    if (completion->generation != expected_generation ||
        __atomic_load_n(&pair->generation, __ATOMIC_ACQUIRE) !=
            expected_generation) {
        return MBOX2_USB_RING_ADAPTER_STALE_GENERATION;
    }
    if (completion->transfer_status != 0) {
        return MBOX2_USB_RING_ADAPTER_TRANSFER_FAILED;
    }

    uint64_t total_frames = 0;
    uint32_t silenced_frames = 0;
    uint32_t expected_offset = 0;
    for (uint32_t i = 0;
         i < MBOX2_ADAPTIVE_READ_COMPLETION_FRAME_COUNT; ++i) {
        const Mbox2AdaptiveReadCompletedFrame *frame =
            &completion->frames[i];
        const uint32_t expected_bytes =
            (uint32_t)frame->expected_sample_frames *
            MBOX2_PACKED_S24_STEREO_FRAME_BYTES;
        const uint64_t end =
            (uint64_t)frame->offset + frame->requested_bytes;

        if (frame->offset != expected_offset ||
            frame->expected_sample_frames == 0 ||
            frame->expected_sample_frames >
                MBOX2_USB_PACKET_MAX_SAMPLE_FRAMES ||
            frame->requested_bytes != expected_bytes ||
            frame->transferred_bytes > frame->requested_bytes ||
            end > completion->payload_bytes) {
            return MBOX2_USB_RING_ADAPTER_INVALID;
        }

        total_frames += frame->expected_sample_frames;
        expected_offset += frame->requested_bytes;
        if (frame->status != 0) {
            silenced_frames += frame->expected_sample_frames;
        } else {
            /* A partially received six-byte stereo frame also contains
             * zero-filled bytes, so count it as incomplete (floor division).
             */
            const uint32_t received =
                (uint32_t)frame->transferred_bytes /
                MBOX2_PACKED_S24_STEREO_FRAME_BYTES;
            silenced_frames += frame->expected_sample_frames - received;
        }
    }

    if (expected_offset != completion->payload_bytes) {
        return MBOX2_USB_RING_ADAPTER_INVALID;
    }

    const uint64_t write =
        __atomic_load_n(&ring->write_frame, __ATOMIC_RELAXED);
    const uint64_t read =
        __atomic_load_n(&pair->read_frame, __ATOMIC_ACQUIRE);
    if (write < read || write > UINT64_MAX - total_frames) {
        return MBOX2_USB_RING_ADAPTER_COUNTER_EXHAUSTED;
    }
    const uint64_t used = write - read;
    if (used > pair->capacity_frames) {
        return MBOX2_USB_RING_ADAPTER_INVALID;
    }
    if (total_frames > pair->capacity_frames - used) {
        return MBOX2_USB_RING_ADAPTER_CAPTURE_FULL;
    }

    bool partial = false;
    for (uint32_t i = 0;
         i < MBOX2_ADAPTIVE_READ_COMPLETION_FRAME_COUNT; ++i) {
        const Mbox2AdaptiveReadCompletedFrame *frame =
            &completion->frames[i];
        const uint16_t actual =
            frame->status == 0 ? frame->transferred_bytes : 0;
        const uint8_t *frame_payload =
            actual == 0 ? NULL : payload + frame->offset;
        const Mbox2PackedCaptureResult pushed =
            Mbox2PackedCaptureRingPushIsochPacket(
                pair, ring, slots, frame_payload, actual,
                frame->expected_sample_frames, expected_generation);
        if (pushed == MBOX2_PACKED_CAPTURE_STALE_GENERATION) {
            return MBOX2_USB_RING_ADAPTER_STALE_GENERATION;
        }
        if (pushed == MBOX2_PACKED_CAPTURE_FULL) {
            return MBOX2_USB_RING_ADAPTER_CAPTURE_FULL;
        }
        if (pushed == MBOX2_PACKED_CAPTURE_COUNTER_EXHAUSTED) {
            return MBOX2_USB_RING_ADAPTER_COUNTER_EXHAUSTED;
        }
        if (pushed == MBOX2_PACKED_CAPTURE_UNDERRUN) {
            partial = true;
        } else if (pushed != MBOX2_PACKED_CAPTURE_OK) {
            return MBOX2_USB_RING_ADAPTER_INVALID;
        }
    }

    *zero_filled_sample_frames = silenced_frames;
    return partial
        ? MBOX2_USB_RING_ADAPTER_PARTIAL
        : MBOX2_USB_RING_ADAPTER_OK;
}

/*
 * Build one contiguous packed-S24 OUT payload for an isochronous USB request.
 * Missing absolute sample times are encoded as digital silence and reported
 * through missing_sample_frames. The caller owns the destination buffer.
 */
static inline Mbox2USBRingAdapterResult
Mbox2PackedPlaybackRingCopyUSBPacket(
    Mbox2PackedPlaybackRingState *state,
    const Mbox2PackedPlaybackSlot *slots,
    uint64_t first_sample_time,
    uint32_t frame_count,
    uint64_t expected_generation,
    uint8_t *destination,
    uint32_t destination_capacity,
    uint32_t *missing_sample_frames) {
    if (!state || !slots || (!destination && frame_count != 0) ||
        !missing_sample_frames ||
        frame_count > MBOX2_USB_PACKET_MAX_SAMPLE_FRAMES ||
        frame_count > UINT32_MAX / MBOX2_PACKED_S24_STEREO_FRAME_BYTES) {
        return MBOX2_USB_RING_ADAPTER_INVALID;
    }
    *missing_sample_frames = 0;
    const uint32_t required_bytes =
        frame_count * MBOX2_PACKED_S24_STEREO_FRAME_BYTES;
    if (destination_capacity < required_bytes) {
        return MBOX2_USB_RING_ADAPTER_INVALID;
    }

    Mbox2PackedPlaybackFrame frames[MBOX2_USB_PACKET_MAX_SAMPLE_FRAMES];
    uint32_t missing = 0;
    const Mbox2PackedPlaybackRingResult read =
        Mbox2PackedPlaybackRingReadBatch(
            state, slots, first_sample_time, frame_count,
            expected_generation, frames, &missing);
    if (read == MBOX2_PACKED_PLAYBACK_RING_STALE_GENERATION) {
        return MBOX2_USB_RING_ADAPTER_STALE_GENERATION;
    }
    if (read == MBOX2_PACKED_PLAYBACK_RING_STALE_SAMPLE) {
        return MBOX2_USB_RING_ADAPTER_STALE_SAMPLE;
    }
    if (read == MBOX2_PACKED_PLAYBACK_RING_COUNTER_EXHAUSTED) {
        return MBOX2_USB_RING_ADAPTER_COUNTER_EXHAUSTED;
    }
    if (read != MBOX2_PACKED_PLAYBACK_RING_OK) {
        return MBOX2_USB_RING_ADAPTER_INVALID;
    }

    for (uint32_t i = 0; i < frame_count; ++i) {
        memcpy(destination +
                   (size_t)i * MBOX2_PACKED_S24_STEREO_FRAME_BYTES,
               frames[i].samples.bytes,
               MBOX2_PACKED_S24_STEREO_FRAME_BYTES);
    }
    *missing_sample_frames = missing;
    return missing == 0
        ? MBOX2_USB_RING_ADAPTER_OK
        : MBOX2_USB_RING_ADAPTER_PARTIAL;
}
