#pragma once

#include "mbox2/transport_abi.h"

#include <stdbool.h>
#include <stdint.h>

/*
 * Single-producer/single-consumer capture ring primitives.
 *
 * Preconditions:
 * - slots points to capture_capacity_frames aligned Mbox2CaptureFrame entries.
 * - capacity is a power of two and at least 2.
 * - exactly one producer calls Push and exactly one consumer calls Pop.
 * - generation changes happen only after both sides are quiesced.
 * - channel_count is validated against the active channel count by the caller.
 *
 * Full policy: drop the newest frame (Push returns FULL); never move the
 * consumer-owned read counter from the producer side.
 */

typedef enum Mbox2CaptureRingResult {
    MBOX2_CAPTURE_RING_OK = 0,
    MBOX2_CAPTURE_RING_EMPTY = 1,
    MBOX2_CAPTURE_RING_FULL = 2,
    MBOX2_CAPTURE_RING_STALE_GENERATION = 3,
    MBOX2_CAPTURE_RING_INVALID = 4,
    MBOX2_CAPTURE_RING_COUNTER_EXHAUSTED = 5
} Mbox2CaptureRingResult;

static inline bool Mbox2CaptureRingCapacityIsValid(uint32_t capacity) {
    return capacity >= 2 && (capacity & (capacity - 1)) == 0;
}

static inline Mbox2CaptureRingResult
Mbox2CaptureRingPush(Mbox2TransportRegion* region,
                     Mbox2CaptureFrame* slots,
                     const Mbox2CaptureFrame* frame,
                     uint64_t expected_generation) {
    if (!region || !slots || !frame ||
        !Mbox2CaptureRingCapacityIsValid(region->capture_capacity_frames)) {
        return MBOX2_CAPTURE_RING_INVALID;
    }

    if (Mbox2AtomicLoadAcquire(&region->generation) != expected_generation) {
        return MBOX2_CAPTURE_RING_STALE_GENERATION;
    }

    const uint64_t write = __atomic_load_n(&region->capture_write_frame, __ATOMIC_RELAXED);
    const uint64_t read = Mbox2AtomicLoadAcquire(&region->capture_read_frame);
    if (write < read) {
        return MBOX2_CAPTURE_RING_COUNTER_EXHAUSTED;
    }
    const uint64_t used = write - read;

    if (used > region->capture_capacity_frames) {
        return MBOX2_CAPTURE_RING_INVALID;
    }
    if (used == region->capture_capacity_frames) {
        __atomic_fetch_add(&region->capture_overrun_events, UINT64_C(1), __ATOMIC_RELAXED);
        return MBOX2_CAPTURE_RING_FULL;
    }
    if (write == UINT64_MAX) {
        return MBOX2_CAPTURE_RING_COUNTER_EXHAUSTED;
    }

    slots[write & (region->capture_capacity_frames - 1)] = *frame;
    __atomic_store_n(&region->capture_write_frame, write + 1, __ATOMIC_RELEASE);
    return MBOX2_CAPTURE_RING_OK;
}

static inline Mbox2CaptureRingResult
Mbox2CaptureRingPop(Mbox2TransportRegion* region,
                    const Mbox2CaptureFrame* slots,
                    Mbox2CaptureFrame* frame,
                    uint64_t expected_generation) {
    if (!region || !slots || !frame ||
        !Mbox2CaptureRingCapacityIsValid(region->capture_capacity_frames)) {
        return MBOX2_CAPTURE_RING_INVALID;
    }

    if (Mbox2AtomicLoadAcquire(&region->generation) != expected_generation) {
        return MBOX2_CAPTURE_RING_STALE_GENERATION;
    }

    const uint64_t read = __atomic_load_n(&region->capture_read_frame, __ATOMIC_RELAXED);
    const uint64_t write = Mbox2AtomicLoadAcquire(&region->capture_write_frame);
    if (write < read) {
        return MBOX2_CAPTURE_RING_COUNTER_EXHAUSTED;
    }
    const uint64_t available = write - read;

    if (available > region->capture_capacity_frames) {
        return MBOX2_CAPTURE_RING_INVALID;
    }
    if (available == 0) {
        __atomic_fetch_add(&region->capture_underrun_events, UINT64_C(1), __ATOMIC_RELAXED);
        return MBOX2_CAPTURE_RING_EMPTY;
    }
    if (read == UINT64_MAX) {
        return MBOX2_CAPTURE_RING_COUNTER_EXHAUSTED;
    }

    *frame = slots[read & (region->capture_capacity_frames - 1)];
    __atomic_store_n(&region->capture_read_frame, read + 1, __ATOMIC_RELEASE);
    return MBOX2_CAPTURE_RING_OK;
}
