#pragma once

#include "mbox2/transport_abi_v2.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

/*
 * Absolute-sample-time playback ring. Exactly one serialized writer and one
 * reader are permitted. Sequence is a seqlock: odd while writing, even when
 * published. A missing sample is reported to the engine as silence.
 */

typedef struct Mbox2Playback24Slot {
    uint64_t sequence;
    uint64_t sample_time;
    uint64_t packed_bytes; /* low six bytes contain the packed stereo frame */
} Mbox2Playback24Slot;

typedef enum Mbox2Playback24Result {
    MBOX2_PLAYBACK24_OK = 0,
    MBOX2_PLAYBACK24_MISSING = 1,
    MBOX2_PLAYBACK24_STALE_GENERATION = 2,
    MBOX2_PLAYBACK24_INVALID = 3,
    MBOX2_PLAYBACK24_SEQUENCE_EXHAUSTED = 4,
    MBOX2_PLAYBACK24_STALE_SAMPLE = 5
} Mbox2Playback24Result;

static inline bool Mbox2Playback24CapacityIsValid(uint32_t capacity) {
    return capacity >= 2 && (capacity & (capacity - 1)) == 0;
}

static inline Mbox2Playback24Result
Mbox2Playback24Write(Mbox2Transport24Region* region,
                     Mbox2Playback24Slot* slots,
                     const Mbox2Packed24PlaybackFrame* frame,
                     uint64_t generation) {
    if (!region || !slots || !frame ||
        !Mbox2Playback24CapacityIsValid(region->playback_capacity_frames) ||
        frame->sample_time == UINT64_MAX) {
        return MBOX2_PLAYBACK24_INVALID;
    }
    if (__atomic_load_n(&region->generation, __ATOMIC_ACQUIRE) != generation) {
        __atomic_fetch_add(&region->playback_stale_generation_events, UINT64_C(1), __ATOMIC_RELAXED);
        return MBOX2_PLAYBACK24_STALE_GENERATION;
    }

    Mbox2Playback24Slot* slot =
        &slots[frame->sample_time & (region->playback_capacity_frames - 1)];
    const uint64_t sequence = __atomic_load_n(&slot->sequence, __ATOMIC_SEQ_CST);
    if (sequence & 1) return MBOX2_PLAYBACK24_INVALID;
    if (sequence != 0) {
        const uint64_t existing = __atomic_load_n(&slot->sample_time, __ATOMIC_SEQ_CST);
        if (existing > frame->sample_time) return MBOX2_PLAYBACK24_STALE_SAMPLE;
    }
    if (sequence > UINT64_MAX - UINT64_C(2)) {
        return MBOX2_PLAYBACK24_SEQUENCE_EXHAUSTED;
    }

    uint64_t packed = 0;
    memcpy(&packed, frame->bytes, sizeof(frame->bytes));
    __atomic_store_n(&slot->sequence, sequence + 1, __ATOMIC_SEQ_CST);
    __atomic_store_n(&slot->sample_time, frame->sample_time, __ATOMIC_SEQ_CST);
    __atomic_store_n(&slot->packed_bytes, packed, __ATOMIC_SEQ_CST);
    __atomic_store_n(&slot->sequence, sequence + 2, __ATOMIC_SEQ_CST);
    return MBOX2_PLAYBACK24_OK;
}

static inline Mbox2Playback24Result
Mbox2Playback24Read(Mbox2Transport24Region* region,
                    const Mbox2Playback24Slot* slots,
                    uint64_t sample_time,
                    uint64_t generation,
                    Mbox2Packed24PlaybackFrame* frame) {
    if (!region || !slots || !frame ||
        !Mbox2Playback24CapacityIsValid(region->playback_capacity_frames) ||
        sample_time == UINT64_MAX) {
        return MBOX2_PLAYBACK24_INVALID;
    }
    if (__atomic_load_n(&region->generation, __ATOMIC_ACQUIRE) != generation) {
        __atomic_fetch_add(&region->playback_stale_generation_events, UINT64_C(1), __ATOMIC_RELAXED);
        return MBOX2_PLAYBACK24_STALE_GENERATION;
    }

    const Mbox2Playback24Slot* slot =
        &slots[sample_time & (region->playback_capacity_frames - 1)];
    const uint64_t before = __atomic_load_n(&slot->sequence, __ATOMIC_SEQ_CST);
    if (before == 0 || (before & 1)) {
        __atomic_fetch_add(&region->playback_missing_events, UINT64_C(1), __ATOMIC_RELAXED);
        return MBOX2_PLAYBACK24_MISSING;
    }
    const uint64_t stored_time = __atomic_load_n(&slot->sample_time, __ATOMIC_SEQ_CST);
    const uint64_t packed = __atomic_load_n(&slot->packed_bytes, __ATOMIC_SEQ_CST);
    const uint64_t after = __atomic_load_n(&slot->sequence, __ATOMIC_SEQ_CST);
    if (before != after || (after & 1) || stored_time != sample_time) {
        __atomic_fetch_add(&region->playback_missing_events, UINT64_C(1), __ATOMIC_RELAXED);
        return MBOX2_PLAYBACK24_MISSING;
    }

    frame->sample_time = stored_time;
    memcpy(frame->bytes, &packed, sizeof(frame->bytes));
    memset(frame->reserved, 0, sizeof(frame->reserved));
    return MBOX2_PLAYBACK24_OK;
}
