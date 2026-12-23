#pragma once

/*
 * Bounded bridge between the USB engine's packed-S24 rings and the shared
 * float32 transport consumed by the AudioServerPlugIn.
 *
 * These helpers run on the non-real-time USB/bridge worker, never inside the
 * CoreAudio DoIOOperation callback. They allocate no heap memory and use a
 * fixed 49-frame stack batch for the two capture pairs.
 */

#include "mbox2/capture_ring.h"
#include "mbox2/packed_s24_capture_pair.h"
#include "mbox2/packed_s24_playback_ring.h"
#include "mbox2/pcm_conversion.h"
#include "mbox2/playback_ring.h"

#include <stdint.h>
#include <string.h>

typedef enum Mbox2PCMBridgeResult {
    MBOX2_PCM_BRIDGE_OK = 0,
    MBOX2_PCM_BRIDGE_PARTIAL = 1,
    MBOX2_PCM_BRIDGE_NOT_READY = 2,
    MBOX2_PCM_BRIDGE_CAPTURE_FULL = 3,
    MBOX2_PCM_BRIDGE_STALE_GENERATION = 4,
    MBOX2_PCM_BRIDGE_INVALID = 5,
    MBOX2_PCM_BRIDGE_COUNTER_EXHAUSTED = 6,
    MBOX2_PCM_BRIDGE_STALE_SAMPLE = 7
} Mbox2PCMBridgeResult;

/*
 * Consume a common sample range from the analogue and S/PDIF packed capture
 * rings, convert it to four-channel float32, and publish it to the shared
 * capture FIFO. Preflight reserves enough FIFO capacity before advancing the
 * packed pair's shared read cursor.
 *
 * Preconditions: this is the only producer of the shared capture ring; its
 * consumer may only free space; generation changes happen only while both
 * rings are quiesced.
 */
static inline Mbox2PCMBridgeResult
Mbox2PackedCapturePairDrainToTransport(
    Mbox2PackedCapturePairState *pair,
    Mbox2PackedCaptureRingState *interface4,
    const Mbox2PackedS24StereoFrame *slots4,
    Mbox2PackedCaptureRingState *interface5,
    const Mbox2PackedS24StereoFrame *slots5,
    Mbox2TransportRegion *region,
    Mbox2CaptureFrame *capture_slots,
    uint32_t frame_count,
    uint64_t expected_generation) {
    if (!pair || !interface4 || !slots4 || !interface5 || !slots5 ||
        !region || !capture_slots || interface4 == interface5 ||
        region->active_capture_channels != 4 ||
        !Mbox2CaptureRingCapacityIsValid(region->capture_capacity_frames) ||
        frame_count > MBOX2_CAPTURE_MAX_SAMPLE_FRAMES_PER_USB_PACKET) {
        return MBOX2_PCM_BRIDGE_INVALID;
    }
    if (Mbox2AtomicLoadAcquire(&region->generation) != expected_generation) {
        return MBOX2_PCM_BRIDGE_STALE_GENERATION;
    }

    uint64_t ready_frames = 0;
    const Mbox2PackedCaptureResult ready_result =
        Mbox2PackedCapturePairReadyFrames(
            pair, interface4, interface5, expected_generation, &ready_frames);
    if (ready_result == MBOX2_PACKED_CAPTURE_STALE_GENERATION) {
        return MBOX2_PCM_BRIDGE_STALE_GENERATION;
    }
    if (ready_result != MBOX2_PACKED_CAPTURE_OK) {
        return MBOX2_PCM_BRIDGE_INVALID;
    }
    if (frame_count > ready_frames) {
        return MBOX2_PCM_BRIDGE_NOT_READY;
    }
    if (frame_count == 0) {
        return MBOX2_PCM_BRIDGE_OK;
    }

    const uint64_t write =
        __atomic_load_n(&region->capture_write_frame, __ATOMIC_RELAXED);
    const uint64_t read = Mbox2AtomicLoadAcquire(&region->capture_read_frame);
    if (write < read || write > UINT64_MAX - frame_count) {
        return MBOX2_PCM_BRIDGE_COUNTER_EXHAUSTED;
    }
    const uint64_t used = write - read;
    if (used > region->capture_capacity_frames) {
        return MBOX2_PCM_BRIDGE_INVALID;
    }
    if (frame_count > region->capture_capacity_frames - used) {
        return MBOX2_PCM_BRIDGE_CAPTURE_FULL;
    }

    Mbox2PackedS24QuadFrame packed_frames[
        MBOX2_CAPTURE_MAX_SAMPLE_FRAMES_PER_USB_PACKET];
    const Mbox2PackedCaptureResult read_result =
        Mbox2PackedCapturePairRead(
            pair, interface4, slots4, interface5, slots5,
            packed_frames, frame_count, expected_generation);
    if (read_result == MBOX2_PACKED_CAPTURE_STALE_GENERATION) {
        return MBOX2_PCM_BRIDGE_STALE_GENERATION;
    }
    if (read_result != MBOX2_PACKED_CAPTURE_OK) {
        return read_result == MBOX2_PACKED_CAPTURE_NOT_READY
            ? MBOX2_PCM_BRIDGE_NOT_READY
            : MBOX2_PCM_BRIDGE_INVALID;
    }

    for (uint32_t i = 0; i < frame_count; ++i) {
        Mbox2CaptureFrame frame = {0};
        Mbox2PackedS24QuadToCaptureFrame(&packed_frames[i], &frame);
        const Mbox2CaptureRingResult push_result =
            Mbox2CaptureRingPush(region, capture_slots, &frame,
                                 expected_generation);
        if (push_result == MBOX2_CAPTURE_RING_STALE_GENERATION) {
            return MBOX2_PCM_BRIDGE_STALE_GENERATION;
        }
        if (push_result == MBOX2_CAPTURE_RING_FULL) {
            return MBOX2_PCM_BRIDGE_CAPTURE_FULL;
        }
        if (push_result == MBOX2_CAPTURE_RING_COUNTER_EXHAUSTED) {
            return MBOX2_PCM_BRIDGE_COUNTER_EXHAUSTED;
        }
        if (push_result != MBOX2_CAPTURE_RING_OK) {
            return MBOX2_PCM_BRIDGE_INVALID;
        }
    }
    return MBOX2_PCM_BRIDGE_OK;
}

/*
 * Convert a requested absolute sample-time range from the shared float32
 * playback ring into the USB engine's packed S24_3BE playback ring. Missing
 * float32 frames become packed digital silence and are reported as PARTIAL.
 */
static inline Mbox2PCMBridgeResult
Mbox2TransportPlaybackReadToPackedS24(
    Mbox2TransportRegion *region,
    const Mbox2PlaybackSlot *playback_slots,
    Mbox2PackedPlaybackRingState *packed_state,
    Mbox2PackedPlaybackSlot *packed_slots,
    uint64_t first_sample_time,
    uint32_t frame_count,
    uint64_t expected_generation,
    uint32_t *missing_frames) {
    if (!region || !playback_slots || !packed_state || !packed_slots ||
        !missing_frames ||
        region->active_playback_channels != 2 ||
        !Mbox2PlaybackRingCapacityIsValid(region->playback_capacity_frames) ||
        !Mbox2PackedPlaybackRingCapacityIsValid(packed_state->capacity_frames) ||
        frame_count > packed_state->capacity_frames ||
        (frame_count > 0 &&
         first_sample_time > UINT64_MAX - (uint64_t)(frame_count - 1))) {
        return MBOX2_PCM_BRIDGE_INVALID;
    }
    *missing_frames = 0;

    if (Mbox2AtomicLoadAcquire(&region->generation) != expected_generation) {
        return MBOX2_PCM_BRIDGE_STALE_GENERATION;
    }

    for (uint32_t i = 0; i < frame_count; ++i) {
        const uint64_t sample_time = first_sample_time + i;
        Mbox2PlaybackFrame float_frame = {0};
        const Mbox2PlaybackRingResult read_result =
            Mbox2PlaybackRingRead(
                region, playback_slots, sample_time,
                expected_generation, &float_frame);

        if (read_result == MBOX2_PLAYBACK_RING_STALE_GENERATION) {
            return MBOX2_PCM_BRIDGE_STALE_GENERATION;
        }
        if (read_result == MBOX2_PLAYBACK_RING_MISSING) {
            float_frame.sample_time = sample_time;
            float_frame.samples[0] = 0.0f;
            float_frame.samples[1] = 0.0f;
            ++*missing_frames;
        } else if (read_result != MBOX2_PLAYBACK_RING_OK) {
            return MBOX2_PCM_BRIDGE_INVALID;
        }

        Mbox2PackedPlaybackFrame packed_frame = {0};
        if (!Mbox2PlaybackFrameToPackedS24Stereo(
                &float_frame, &packed_frame)) {
            return MBOX2_PCM_BRIDGE_INVALID;
        }

        const Mbox2PackedPlaybackRingResult write_result =
            Mbox2PackedPlaybackRingWrite(
                packed_state, packed_slots, &packed_frame,
                expected_generation);
        if (write_result == MBOX2_PACKED_PLAYBACK_RING_STALE_GENERATION) {
            return MBOX2_PCM_BRIDGE_STALE_GENERATION;
        }
        if (write_result == MBOX2_PACKED_PLAYBACK_RING_STALE_SAMPLE) {
            return MBOX2_PCM_BRIDGE_STALE_SAMPLE;
        }
        if (write_result == MBOX2_PACKED_PLAYBACK_RING_SEQUENCE_EXHAUSTED ||
            write_result == MBOX2_PACKED_PLAYBACK_RING_COUNTER_EXHAUSTED) {
            return MBOX2_PCM_BRIDGE_COUNTER_EXHAUSTED;
        }
        if (write_result != MBOX2_PACKED_PLAYBACK_RING_OK) {
            return MBOX2_PCM_BRIDGE_INVALID;
        }
    }

    return *missing_frames == 0
        ? MBOX2_PCM_BRIDGE_OK
        : MBOX2_PCM_BRIDGE_PARTIAL;
}
