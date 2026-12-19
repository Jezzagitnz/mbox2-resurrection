#pragma once

/*
 * Absolute-sample-time playback ring for packed S24_3BE stereo frames.
 *
 * One serialized writer publishes Core Audio mix frames at their absolute
 * sample times. One USB engine reader requests the exact sample times needed
 * by each feedback-sized USB packet. A missing/stale slot is rendered as
 * silence by ReadBatch; delayed writes cannot overwrite newer sample times.
 *
 * The six USB bytes are stored verbatim in an atomically accessed 64-bit
 * slot word (two padding bytes are unused). No float32 conversion occurs.
 */

#include "mbox2/packed_s24_frames.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

typedef struct Mbox2PackedPlaybackSlot {
    uint64_t sequence;
    uint64_t sample_time;
    uint64_t packed_samples;
} Mbox2PackedPlaybackSlot;

typedef struct Mbox2PackedPlaybackFrame {
    uint64_t sample_time;
    Mbox2PackedS24StereoFrame samples;
} Mbox2PackedPlaybackFrame;

typedef struct Mbox2PackedPlaybackRingState {
    uint32_t capacity_frames;
    uint32_t reserved;
    uint64_t generation;
    uint64_t missing_events;
    uint64_t stale_generation_events;
    uint64_t stale_sample_events;
    uint64_t sequence_exhausted_events;
} Mbox2PackedPlaybackRingState;

typedef enum Mbox2PackedPlaybackRingResult {
    MBOX2_PACKED_PLAYBACK_RING_OK = 0,
    MBOX2_PACKED_PLAYBACK_RING_MISSING = 1,
    MBOX2_PACKED_PLAYBACK_RING_STALE_GENERATION = 2,
    MBOX2_PACKED_PLAYBACK_RING_INVALID = 3,
    MBOX2_PACKED_PLAYBACK_RING_SEQUENCE_EXHAUSTED = 4,
    MBOX2_PACKED_PLAYBACK_RING_STALE_SAMPLE = 5,
    MBOX2_PACKED_PLAYBACK_RING_COUNTER_EXHAUSTED = 6
} Mbox2PackedPlaybackRingResult;

static inline bool
Mbox2PackedPlaybackRingAtomicsAreLockFree(void) {
    uint64_t wide = 0;
    uint32_t narrow = 0;
    return __atomic_is_lock_free(sizeof(wide), &wide) &&
           __atomic_is_lock_free(sizeof(narrow), &narrow);
}

static inline bool
Mbox2PackedPlaybackRingCapacityIsValid(uint32_t capacity) {
    return capacity >= 2 && (capacity & (capacity - 1)) == 0;
}

/* Initialise only while the writer and reader are quiesced. */
static inline bool
Mbox2PackedPlaybackRingInit(Mbox2PackedPlaybackRingState *state,
                            Mbox2PackedPlaybackSlot *slots,
                            uint32_t capacity,
                            uint64_t generation) {
    if (!state || !slots ||
        !Mbox2PackedPlaybackRingCapacityIsValid(capacity)) {
        return false;
    }

    state->capacity_frames = capacity;
    state->reserved = 0;
    __atomic_store_n(&state->generation, generation, __ATOMIC_RELAXED);
    __atomic_store_n(&state->missing_events, UINT64_C(0), __ATOMIC_RELAXED);
    __atomic_store_n(&state->stale_generation_events, UINT64_C(0), __ATOMIC_RELAXED);
    __atomic_store_n(&state->stale_sample_events, UINT64_C(0), __ATOMIC_RELAXED);
    __atomic_store_n(&state->sequence_exhausted_events, UINT64_C(0), __ATOMIC_RELAXED);

    for (uint32_t i = 0; i < capacity; ++i) {
        __atomic_store_n(&slots[i].sequence, UINT64_C(0), __ATOMIC_RELAXED);
        __atomic_store_n(&slots[i].sample_time, UINT64_C(0), __ATOMIC_RELAXED);
        __atomic_store_n(&slots[i].packed_samples, UINT64_C(0), __ATOMIC_RELAXED);
    }
    return true;
}

static inline Mbox2PackedPlaybackRingResult
Mbox2PackedPlaybackRingWrite(Mbox2PackedPlaybackRingState *state,
                             Mbox2PackedPlaybackSlot *slots,
                             const Mbox2PackedPlaybackFrame *frame,
                             uint64_t expected_generation) {
    if (!state || !slots || !frame ||
        !Mbox2PackedPlaybackRingCapacityIsValid(state->capacity_frames)) {
        return MBOX2_PACKED_PLAYBACK_RING_INVALID;
    }
    if (__atomic_load_n(&state->generation, __ATOMIC_ACQUIRE) !=
        expected_generation) {
        __atomic_fetch_add(&state->stale_generation_events, UINT64_C(1),
                           __ATOMIC_RELAXED);
        return MBOX2_PACKED_PLAYBACK_RING_STALE_GENERATION;
    }

    Mbox2PackedPlaybackSlot *slot =
        &slots[frame->sample_time & (state->capacity_frames - 1)];
    const uint64_t sequence =
        __atomic_load_n(&slot->sequence, __ATOMIC_SEQ_CST);
    if (sequence & 1) {
        return MBOX2_PACKED_PLAYBACK_RING_INVALID;
    }

    if (sequence != 0) {
        const uint64_t existing_sample_time =
            __atomic_load_n(&slot->sample_time, __ATOMIC_SEQ_CST);
        if (existing_sample_time > frame->sample_time) {
            __atomic_fetch_add(&state->stale_sample_events, UINT64_C(1),
                               __ATOMIC_RELAXED);
            return MBOX2_PACKED_PLAYBACK_RING_STALE_SAMPLE;
        }
    }

    if (sequence > UINT64_MAX - UINT64_C(2)) {
        __atomic_fetch_add(&state->sequence_exhausted_events, UINT64_C(1),
                           __ATOMIC_RELAXED);
        return MBOX2_PACKED_PLAYBACK_RING_SEQUENCE_EXHAUSTED;
    }

    uint64_t packed = 0;
    memcpy(&packed, frame->samples.bytes, MBOX2_PACKED_S24_STEREO_FRAME_BYTES);

    __atomic_store_n(&slot->sequence, sequence + 1, __ATOMIC_SEQ_CST);
    __atomic_store_n(&slot->sample_time, frame->sample_time, __ATOMIC_SEQ_CST);
    __atomic_store_n(&slot->packed_samples, packed, __ATOMIC_SEQ_CST);
    __atomic_store_n(&slot->sequence, sequence + 2, __ATOMIC_SEQ_CST);
    return MBOX2_PACKED_PLAYBACK_RING_OK;
}

static inline Mbox2PackedPlaybackRingResult
Mbox2PackedPlaybackRingRead(Mbox2PackedPlaybackRingState *state,
                            const Mbox2PackedPlaybackSlot *slots,
                            uint64_t requested_sample_time,
                            uint64_t expected_generation,
                            Mbox2PackedPlaybackFrame *frame) {
    if (!state || !slots || !frame ||
        !Mbox2PackedPlaybackRingCapacityIsValid(state->capacity_frames)) {
        return MBOX2_PACKED_PLAYBACK_RING_INVALID;
    }
    if (__atomic_load_n(&state->generation, __ATOMIC_ACQUIRE) !=
        expected_generation) {
        __atomic_fetch_add(&state->stale_generation_events, UINT64_C(1),
                           __ATOMIC_RELAXED);
        return MBOX2_PACKED_PLAYBACK_RING_STALE_GENERATION;
    }

    const Mbox2PackedPlaybackSlot *slot =
        &slots[requested_sample_time & (state->capacity_frames - 1)];
    const uint64_t before =
        __atomic_load_n(&slot->sequence, __ATOMIC_SEQ_CST);
    if (before == 0 || (before & 1)) {
        __atomic_fetch_add(&state->missing_events, UINT64_C(1),
                           __ATOMIC_RELAXED);
        return MBOX2_PACKED_PLAYBACK_RING_MISSING;
    }

    const uint64_t sample_time =
        __atomic_load_n(&slot->sample_time, __ATOMIC_SEQ_CST);
    const uint64_t packed =
        __atomic_load_n(&slot->packed_samples, __ATOMIC_SEQ_CST);
    const uint64_t after =
        __atomic_load_n(&slot->sequence, __ATOMIC_SEQ_CST);

    if (before != after || (after & 1) ||
        sample_time != requested_sample_time) {
        __atomic_fetch_add(&state->missing_events, UINT64_C(1),
                           __ATOMIC_RELAXED);
        return MBOX2_PACKED_PLAYBACK_RING_MISSING;
    }

    frame->sample_time = sample_time;
    memcpy(frame->samples.bytes, &packed,
           MBOX2_PACKED_S24_STEREO_FRAME_BYTES);
    return MBOX2_PACKED_PLAYBACK_RING_OK;
}

/*
 * Read consecutive absolute sample times for one USB packet. Missing/stale
 * slots become packed digital silence; other errors abort the batch.
 */
static inline Mbox2PackedPlaybackRingResult
Mbox2PackedPlaybackRingReadBatch(
    Mbox2PackedPlaybackRingState *state,
    const Mbox2PackedPlaybackSlot *slots,
    uint64_t first_sample_time,
    uint32_t frame_count,
    uint64_t expected_generation,
    Mbox2PackedPlaybackFrame *output,
    uint32_t *missing_frames) {
    if (!state || !slots || (!output && frame_count) || !missing_frames ||
        !Mbox2PackedPlaybackRingCapacityIsValid(state->capacity_frames)) {
        return MBOX2_PACKED_PLAYBACK_RING_INVALID;
    }
    if (frame_count > UINT64_MAX - first_sample_time) {
        return MBOX2_PACKED_PLAYBACK_RING_COUNTER_EXHAUSTED;
    }

    uint32_t missing = 0;
    for (uint32_t i = 0; i < frame_count; ++i) {
        const uint64_t sample_time = first_sample_time + i;
        const Mbox2PackedPlaybackRingResult result =
            Mbox2PackedPlaybackRingRead(
                state, slots, sample_time, expected_generation, &output[i]);
        if (result == MBOX2_PACKED_PLAYBACK_RING_MISSING) {
            output[i].sample_time = sample_time;
            memset(output[i].samples.bytes, 0,
                   MBOX2_PACKED_S24_STEREO_FRAME_BYTES);
            ++missing;
        } else if (result != MBOX2_PACKED_PLAYBACK_RING_OK) {
            return result;
        }
    }

    *missing_frames = missing;
    return MBOX2_PACKED_PLAYBACK_RING_OK;
}
