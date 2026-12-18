#pragma once

#include "mbox2/transport_abi_v2.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/* Single producer / single consumer. Drop newest on full; never overwrite
 * unread capture data. Slot payload is 12 packed 24-bit big-endian bytes. */

typedef enum Mbox2Capture24Result {
    MBOX2_CAPTURE24_OK = 0,
    MBOX2_CAPTURE24_EMPTY = 1,
    MBOX2_CAPTURE24_FULL = 2,
    MBOX2_CAPTURE24_STALE_GENERATION = 3,
    MBOX2_CAPTURE24_INVALID = 4,
    MBOX2_CAPTURE24_COUNTER_EXHAUSTED = 5
} Mbox2Capture24Result;

static inline bool Mbox2Capture24CapacityIsValid(uint32_t capacity) {
    return capacity >= 2 && (capacity & (capacity - 1)) == 0;
}

static inline Mbox2Capture24Result
Mbox2Capture24Push(Mbox2Transport24Region* region,
                   Mbox2Packed24CaptureFrame* slots,
                   const Mbox2Packed24CaptureFrame* frame,
                   uint64_t generation) {
    if (!region || !slots || !frame ||
        !Mbox2Capture24CapacityIsValid(region->capture_capacity_frames)) {
        return MBOX2_CAPTURE24_INVALID;
    }
    if (__atomic_load_n(&region->generation, __ATOMIC_ACQUIRE) != generation) {
        return MBOX2_CAPTURE24_STALE_GENERATION;
    }
    const uint64_t write = __atomic_load_n(&region->capture_write_frame, __ATOMIC_RELAXED);
    const uint64_t read = __atomic_load_n(&region->capture_read_frame, __ATOMIC_ACQUIRE);
    if (write < read || write == UINT64_MAX) return MBOX2_CAPTURE24_COUNTER_EXHAUSTED;
    const uint64_t used = write - read;
    if (used > region->capture_capacity_frames) return MBOX2_CAPTURE24_INVALID;
    if (used == region->capture_capacity_frames) {
        __atomic_fetch_add(&region->capture_overrun_events, UINT64_C(1), __ATOMIC_RELAXED);
        return MBOX2_CAPTURE24_FULL;
    }
    slots[write & (region->capture_capacity_frames - 1)] = *frame;
    __atomic_store_n(&region->capture_write_frame, write + 1, __ATOMIC_RELEASE);
    return MBOX2_CAPTURE24_OK;
}

static inline Mbox2Capture24Result
Mbox2Capture24Pop(Mbox2Transport24Region* region,
                  const Mbox2Packed24CaptureFrame* slots,
                  Mbox2Packed24CaptureFrame* frame,
                  uint64_t generation) {
    if (!region || !slots || !frame ||
        !Mbox2Capture24CapacityIsValid(region->capture_capacity_frames)) {
        return MBOX2_CAPTURE24_INVALID;
    }
    if (__atomic_load_n(&region->generation, __ATOMIC_ACQUIRE) != generation) {
        return MBOX2_CAPTURE24_STALE_GENERATION;
    }
    const uint64_t read = __atomic_load_n(&region->capture_read_frame, __ATOMIC_RELAXED);
    const uint64_t write = __atomic_load_n(&region->capture_write_frame, __ATOMIC_ACQUIRE);
    if (write < read || read == UINT64_MAX) return MBOX2_CAPTURE24_COUNTER_EXHAUSTED;
    const uint64_t available = write - read;
    if (available > region->capture_capacity_frames) return MBOX2_CAPTURE24_INVALID;
    if (available == 0) {
        __atomic_fetch_add(&region->capture_underrun_events, UINT64_C(1), __ATOMIC_RELAXED);
        return MBOX2_CAPTURE24_EMPTY;
    }
    *frame = slots[read & (region->capture_capacity_frames - 1)];
    __atomic_store_n(&region->capture_read_frame, read + 1, __ATOMIC_RELEASE);
    return MBOX2_CAPTURE24_OK;
}
