#pragma once

#include "mbox2/capture_ring.h"
#include "mbox2/playback_ring.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
#define MBOX2_TRANSPORT_ALIGNOF(type) alignof(type)
#else
#define MBOX2_TRANSPORT_ALIGNOF(type) _Alignof(type)
#endif

/*
 * Validate an already-created shared-memory region before either process
 * follows its offsets. This is deliberately pure: it does not map memory,
 * allocate, perform IPC, or touch USB/Core Audio.
 */

typedef enum Mbox2TransportLayoutResult {
    MBOX2_TRANSPORT_LAYOUT_OK = 0,
    MBOX2_TRANSPORT_LAYOUT_NULL = 1,
    MBOX2_TRANSPORT_LAYOUT_BAD_MAGIC = 2,
    MBOX2_TRANSPORT_LAYOUT_BAD_VERSION = 3,
    MBOX2_TRANSPORT_LAYOUT_BAD_HEADER_SIZE = 4,
    MBOX2_TRANSPORT_LAYOUT_BAD_REGION_SIZE = 5,
    MBOX2_TRANSPORT_LAYOUT_BAD_CHANNEL_COUNT = 6,
    MBOX2_TRANSPORT_LAYOUT_BAD_SAMPLE_RATE = 7,
    MBOX2_TRANSPORT_LAYOUT_BAD_CAPTURE_CAPACITY = 8,
    MBOX2_TRANSPORT_LAYOUT_BAD_PLAYBACK_CAPACITY = 9,
    MBOX2_TRANSPORT_LAYOUT_BAD_CAPTURE_OFFSET = 10,
    MBOX2_TRANSPORT_LAYOUT_BAD_PLAYBACK_OFFSET = 11,
    MBOX2_TRANSPORT_LAYOUT_RING_OVERLAP = 12
} Mbox2TransportLayoutResult;

static inline uint64_t
Mbox2TransportLayoutEnd(uint32_t offset, uint32_t capacity, size_t slot_size) {
    return (uint64_t)offset + (uint64_t)capacity * (uint64_t)slot_size;
}

static inline Mbox2TransportLayoutResult
Mbox2TransportLayoutValidate(const Mbox2TransportRegion* region,
                             size_t mapping_bytes) {
    if (!region) {
        return MBOX2_TRANSPORT_LAYOUT_NULL;
    }
    /*
     * The fixed header must fit in the caller's mapping before any field is
     * read. In particular, checking region_bytes below is too late if the
     * mapping itself ends partway through Mbox2TransportRegion.
     */
    if (mapping_bytes < sizeof(Mbox2TransportRegion)) {
        return MBOX2_TRANSPORT_LAYOUT_BAD_REGION_SIZE;
    }
    if (region->magic != MBOX2_TRANSPORT_MAGIC) {
        return MBOX2_TRANSPORT_LAYOUT_BAD_MAGIC;
    }
    if (region->abi_version != MBOX2_TRANSPORT_ABI_VERSION) {
        return MBOX2_TRANSPORT_LAYOUT_BAD_VERSION;
    }
    if (region->header_bytes != sizeof(Mbox2TransportRegion)) {
        return MBOX2_TRANSPORT_LAYOUT_BAD_HEADER_SIZE;
    }
    if (region->region_bytes < sizeof(Mbox2TransportRegion) ||
        region->region_bytes > mapping_bytes) {
        return MBOX2_TRANSPORT_LAYOUT_BAD_REGION_SIZE;
    }
    if (region->active_capture_channels == 0 ||
        region->active_capture_channels > MBOX2_TRANSPORT_MAX_CAPTURE_CHANNELS ||
        region->active_playback_channels == 0 ||
        region->active_playback_channels > MBOX2_TRANSPORT_MAX_PLAYBACK_CHANNELS) {
        return MBOX2_TRANSPORT_LAYOUT_BAD_CHANNEL_COUNT;
    }
    if (region->sample_rate != 44100 && region->sample_rate != 48000) {
        return MBOX2_TRANSPORT_LAYOUT_BAD_SAMPLE_RATE;
    }
    if (!Mbox2CaptureRingCapacityIsValid(region->capture_capacity_frames)) {
        return MBOX2_TRANSPORT_LAYOUT_BAD_CAPTURE_CAPACITY;
    }
    if (!Mbox2PlaybackRingCapacityIsValid(region->playback_capacity_frames)) {
        return MBOX2_TRANSPORT_LAYOUT_BAD_PLAYBACK_CAPACITY;
    }

    const uint64_t capture_end =
        Mbox2TransportLayoutEnd(region->capture_ring_offset,
                                region->capture_capacity_frames,
                                sizeof(Mbox2CaptureFrame));
    const uint64_t playback_end =
        Mbox2TransportLayoutEnd(region->playback_ring_offset,
                                region->playback_capacity_frames,
                                sizeof(Mbox2PlaybackSlot));

    if (region->capture_ring_offset < sizeof(Mbox2TransportRegion) ||
        (region->capture_ring_offset % MBOX2_TRANSPORT_ALIGNOF(Mbox2CaptureFrame)) != 0 ||
        capture_end > region->region_bytes) {
        return MBOX2_TRANSPORT_LAYOUT_BAD_CAPTURE_OFFSET;
    }
    if (region->playback_ring_offset < sizeof(Mbox2TransportRegion) ||
        (region->playback_ring_offset % MBOX2_TRANSPORT_ALIGNOF(Mbox2PlaybackSlot)) != 0 ||
        playback_end > region->region_bytes) {
        return MBOX2_TRANSPORT_LAYOUT_BAD_PLAYBACK_OFFSET;
    }
    if ((uint64_t)region->capture_ring_offset < playback_end &&
        (uint64_t)region->playback_ring_offset < capture_end) {
        return MBOX2_TRANSPORT_LAYOUT_RING_OVERLAP;
    }
    return MBOX2_TRANSPORT_LAYOUT_OK;
}
