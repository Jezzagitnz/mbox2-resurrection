#pragma once

#include "mbox2/transport_abi.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/*
 * Time-addressed playback ring.
 *
 * Exactly one serialized writer publishes frames; one engine reader consumes
 * requested sample times. Every shared slot field is accessed atomically so
 * a reader never races a writer even when a slot is being replaced.
 *
 * A missing/stale sample is silence at the caller. Writes farther apart than
 * the ring capacity may replace older pending samples with the same slot index.
 */

typedef struct Mbox2PlaybackSlot {
    uint64_t sequence;
    uint64_t sample_time;
    uint32_t sample_bits[MBOX2_TRANSPORT_MAX_PLAYBACK_CHANNELS];
} Mbox2PlaybackSlot;

typedef enum Mbox2PlaybackRingResult {
    MBOX2_PLAYBACK_RING_OK = 0,
    MBOX2_PLAYBACK_RING_MISSING = 1,
    MBOX2_PLAYBACK_RING_STALE_GENERATION = 2,
    MBOX2_PLAYBACK_RING_INVALID = 3,
    MBOX2_PLAYBACK_RING_SEQUENCE_EXHAUSTED = 4,
    MBOX2_PLAYBACK_RING_STALE_SAMPLE = 5
} Mbox2PlaybackRingResult;

static inline bool Mbox2PlaybackRingAtomicsAreLockFree(void) {
    uint64_t wide = 0;
    uint32_t narrow = 0;
    return __atomic_is_lock_free(sizeof(wide), &wide) &&
           __atomic_is_lock_free(sizeof(narrow), &narrow);
}

static inline bool Mbox2PlaybackRingCapacityIsValid(uint32_t capacity) {
    return capacity >= 2 && (capacity & (capacity - 1)) == 0;
}

static inline Mbox2PlaybackRingResult
Mbox2PlaybackRingWrite(Mbox2TransportRegion* region,
                       Mbox2PlaybackSlot* slots,
                       const Mbox2PlaybackFrame* frame,
                       uint64_t expected_generation) {
    if (!region || !slots || !frame ||
        !Mbox2PlaybackRingCapacityIsValid(region->playback_capacity_frames)) {
        return MBOX2_PLAYBACK_RING_INVALID;
    }
    if (Mbox2AtomicLoadAcquire(&region->generation) != expected_generation) {
        __atomic_fetch_add(&region->playback_stale_generation_events, UINT64_C(1), __ATOMIC_RELAXED);
        return MBOX2_PLAYBACK_RING_STALE_GENERATION;
    }

    Mbox2PlaybackSlot* slot =
        &slots[frame->sample_time & (region->playback_capacity_frames - 1)];
    const uint64_t sequence = __atomic_load_n(&slot->sequence, __ATOMIC_SEQ_CST);
    if (sequence & 1) {
        return MBOX2_PLAYBACK_RING_INVALID;
    }
    /*
     * A delayed block must not replace a newer sample that hashes to this
     * slot. Rewriting the same absolute sample time remains permitted.
     */
    if (sequence != 0) {
        const uint64_t existing_sample_time =
            __atomic_load_n(&slot->sample_time, __ATOMIC_SEQ_CST);
        if (existing_sample_time > frame->sample_time) {
            return MBOX2_PLAYBACK_RING_STALE_SAMPLE;
        }
    }
    /* Never wrap the slot sequence: wrapping could create an ABA snapshot. */
    if (sequence > UINT64_MAX - UINT64_C(2)) {
        return MBOX2_PLAYBACK_RING_SEQUENCE_EXHAUSTED;
    }

    __atomic_store_n(&slot->sequence, sequence + 1, __ATOMIC_SEQ_CST);
    __atomic_store_n(&slot->sample_time, frame->sample_time, __ATOMIC_SEQ_CST);

    uint32_t bits[2];
    memcpy(&bits[0], &frame->samples[0], sizeof(uint32_t));
    memcpy(&bits[1], &frame->samples[1], sizeof(uint32_t));
    __atomic_store_n(&slot->sample_bits[0], bits[0], __ATOMIC_SEQ_CST);
    __atomic_store_n(&slot->sample_bits[1], bits[1], __ATOMIC_SEQ_CST);

    __atomic_store_n(&slot->sequence, sequence + 2, __ATOMIC_SEQ_CST);
    return MBOX2_PLAYBACK_RING_OK;
}

static inline Mbox2PlaybackRingResult
Mbox2PlaybackRingRead(Mbox2TransportRegion* region,
                      const Mbox2PlaybackSlot* slots,
                      uint64_t requested_sample_time,
                      uint64_t expected_generation,
                      Mbox2PlaybackFrame* frame) {
    if (!region || !slots || !frame ||
        !Mbox2PlaybackRingCapacityIsValid(region->playback_capacity_frames)) {
        return MBOX2_PLAYBACK_RING_INVALID;
    }
    if (Mbox2AtomicLoadAcquire(&region->generation) != expected_generation) {
        __atomic_fetch_add(&region->playback_stale_generation_events, UINT64_C(1), __ATOMIC_RELAXED);
        return MBOX2_PLAYBACK_RING_STALE_GENERATION;
    }

    const Mbox2PlaybackSlot* slot =
        &slots[requested_sample_time & (region->playback_capacity_frames - 1)];
    const uint64_t before = __atomic_load_n(&slot->sequence, __ATOMIC_SEQ_CST);
    /* Sequence zero is the never-published state after ring initialisation. */
    if (before == 0) {
        __atomic_fetch_add(&region->playback_missing_events, UINT64_C(1), __ATOMIC_RELAXED);
        return MBOX2_PLAYBACK_RING_MISSING;
    }
    if (before & 1) {
        __atomic_fetch_add(&region->playback_missing_events, UINT64_C(1), __ATOMIC_RELAXED);
        return MBOX2_PLAYBACK_RING_MISSING;
    }

    const uint64_t sample_time =
        __atomic_load_n(&slot->sample_time, __ATOMIC_SEQ_CST);
    const uint32_t left =
        __atomic_load_n(&slot->sample_bits[0], __ATOMIC_SEQ_CST);
    const uint32_t right =
        __atomic_load_n(&slot->sample_bits[1], __ATOMIC_SEQ_CST);
    const uint64_t after = __atomic_load_n(&slot->sequence, __ATOMIC_SEQ_CST);

    if (before != after || (after & 1) || sample_time != requested_sample_time) {
        __atomic_fetch_add(&region->playback_missing_events, UINT64_C(1), __ATOMIC_RELAXED);
        return MBOX2_PLAYBACK_RING_MISSING;
    }

    frame->sample_time = sample_time;
    memcpy(&frame->samples[0], &left, sizeof(uint32_t));
    memcpy(&frame->samples[1], &right, sizeof(uint32_t));
    return MBOX2_PLAYBACK_RING_OK;
}
