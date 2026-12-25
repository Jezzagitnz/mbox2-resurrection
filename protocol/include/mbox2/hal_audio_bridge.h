#pragma once

#include "mbox2/capture_ring.h"
#include "mbox2/playback_ring.h"

#include <stdint.h>
#include <string.h>

/*
 * Allocation-free adapter between AudioServerPlugIn-style interleaved float32
 * buffers and the shared transport rings.
 *
 * The HAL callback supplies the absolute output sample time for WriteMix.
 * Capture remains a FIFO; playback is time-addressed so overlapping/multi-client
 * WriteMix calls land at their requested sample positions rather than append order.
 *
 * These helpers make no Core Audio calls and take no locks. They are suitable
 * for use inside a real-time callback after the mapping and ring pointers have
 * already been validated and retained by the owning object.
 */

typedef enum Mbox2HALBridgeResult {
    MBOX2_HAL_BRIDGE_OK = 0,
    MBOX2_HAL_BRIDGE_PARTIAL = 1,
    MBOX2_HAL_BRIDGE_STALE_GENERATION = 2,
    MBOX2_HAL_BRIDGE_INVALID = 3,
    MBOX2_HAL_BRIDGE_SAMPLE_TIME_EXHAUSTED = 4,
    MBOX2_HAL_BRIDGE_STALE_SAMPLE = 5
} Mbox2HALBridgeResult;

typedef struct Mbox2HALBridgeTransfer {
    uint32_t frames_transferred;
    uint32_t frames_silenced;
    Mbox2HALBridgeResult result;
} Mbox2HALBridgeTransfer;

/*
 * Capture FIFO -> HAL input buffer.
 * The destination is interleaved four-channel float32. Any unavailable frames
 * are explicitly zero-filled so stale buffer contents can never leak to clients.
 */
static inline Mbox2HALBridgeTransfer
Mbox2HALBridgeReadInput(Mbox2TransportRegion* region,
                        const Mbox2CaptureFrame* capture_slots,
                        float* interleaved_destination,
                        uint32_t frame_count,
                        uint64_t expected_generation) {
    Mbox2HALBridgeTransfer transfer = {0, 0, MBOX2_HAL_BRIDGE_OK};
    if (!region || !capture_slots || !interleaved_destination ||
        region->active_capture_channels == 0 ||
        region->active_capture_channels > MBOX2_TRANSPORT_MAX_CAPTURE_CHANNELS) {
        transfer.result = MBOX2_HAL_BRIDGE_INVALID;
        return transfer;
    }

    for (uint32_t frame_index = 0; frame_index < frame_count; ++frame_index) {
        Mbox2CaptureFrame frame;
        const Mbox2CaptureRingResult result =
            Mbox2CaptureRingPop(region, capture_slots, &frame, expected_generation);

        float* destination = interleaved_destination +
            (size_t)frame_index * region->active_capture_channels;

        if (result == MBOX2_CAPTURE_RING_OK) {
            for (uint16_t channel = 0;
                 channel < region->active_capture_channels; ++channel) {
                destination[channel] = frame.samples[channel];
            }
            transfer.frames_transferred++;
            continue;
        }

        if (result == MBOX2_CAPTURE_RING_EMPTY) {
            memset(destination, 0,
                   (size_t)region->active_capture_channels * sizeof(float));
            transfer.frames_silenced++;
            transfer.result = MBOX2_HAL_BRIDGE_PARTIAL;
            continue;
        }

        if (result == MBOX2_CAPTURE_RING_STALE_GENERATION) {
            const uint32_t remaining = frame_count - frame_index;
            memset(destination, 0,
                   (size_t)remaining * region->active_capture_channels * sizeof(float));
            transfer.frames_silenced += remaining;
            transfer.result = MBOX2_HAL_BRIDGE_STALE_GENERATION;
            return transfer;
        }

        const uint32_t remaining = frame_count - frame_index;
        memset(destination, 0,
               (size_t)remaining * region->active_capture_channels * sizeof(float));
        transfer.frames_silenced += remaining;
        transfer.result = MBOX2_HAL_BRIDGE_INVALID;
        return transfer;
    }
    return transfer;
}

/*
 * HAL WriteMix buffer -> time-addressed playback ring.
 * Repeated calls for the same sample-time range overwrite those positions;
 * a delayed call cannot replace a slot containing a newer absolute sample time.
 */
static inline Mbox2HALBridgeTransfer
Mbox2HALBridgeWriteMix(Mbox2TransportRegion* region,
                       Mbox2PlaybackSlot* playback_slots,
                       const float* interleaved_stereo_source,
                       uint64_t base_sample_time,
                       uint32_t frame_count,
                       uint64_t expected_generation) {
    Mbox2HALBridgeTransfer transfer = {0, 0, MBOX2_HAL_BRIDGE_OK};
    if (!region || !playback_slots || !interleaved_stereo_source ||
        region->active_playback_channels != MBOX2_TRANSPORT_MAX_PLAYBACK_CHANNELS) {
        transfer.result = MBOX2_HAL_BRIDGE_INVALID;
        return transfer;
    }
    if (frame_count > 0 &&
        base_sample_time > UINT64_MAX - (uint64_t)(frame_count - 1)) {
        transfer.result = MBOX2_HAL_BRIDGE_SAMPLE_TIME_EXHAUSTED;
        return transfer;
    }

    for (uint32_t frame_index = 0; frame_index < frame_count; ++frame_index) {
        const float* source = interleaved_stereo_source + (size_t)frame_index * 2;
        Mbox2PlaybackFrame frame = {
            .sample_time = base_sample_time + frame_index,
            .samples = {source[0], source[1]}
        };
        const Mbox2PlaybackRingResult result =
            Mbox2PlaybackRingWrite(region, playback_slots, &frame, expected_generation);

        if (result == MBOX2_PLAYBACK_RING_OK) {
            transfer.frames_transferred++;
            continue;
        }
        if (result == MBOX2_PLAYBACK_RING_STALE_GENERATION) {
            transfer.result = MBOX2_HAL_BRIDGE_STALE_GENERATION;
        } else if (result == MBOX2_PLAYBACK_RING_STALE_SAMPLE) {
            transfer.result = MBOX2_HAL_BRIDGE_STALE_SAMPLE;
        } else {
            transfer.result = MBOX2_HAL_BRIDGE_INVALID;
        }
        return transfer;
    }
    return transfer;
}
