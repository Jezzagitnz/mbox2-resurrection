#pragma once

/*
 * Bounded request ownership for the original Mbox 2 AdaptiveRead capture path.
 *
 * This pool deliberately does not choose a queue depth: the original
 * AdaptiveRead request-count constant has not been established in the source
 * evidence. The caller supplies storage and capacity. Each request represents
 * two consecutive full-speed USB frames, matching the decoded original
 * AdaptiveRead frame-list shape.
 *
 * State transitions are serialized by the USB engine's control/event thread.
 * A USB completion callback should copy its compact result into an engine
 * event and return; it must not call this pool from a HAL real-time callback.
 *
 * A successful aggregate transfer may still contain per-frame errors or short
 * packets. Those details are retained for the capture-ring adapter, which can
 * apply the original zero-fill policy without compressing sample time.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define MBOX2_ADAPTIVE_READ_FRAMES_PER_LIST 2
#define MBOX2_ADAPTIVE_READ_MAX_PACKET_BYTES 296
#define MBOX2_ADAPTIVE_READ_BYTES_PER_SAMPLE_FRAME 6
#define MBOX2_ADAPTIVE_READ_MAX_SAMPLE_FRAMES_PER_USB_FRAME 49

typedef enum Mbox2AdaptiveReadRequestState {
    MBOX2_ADAPTIVE_READ_REQUEST_FREE = 0,
    MBOX2_ADAPTIVE_READ_REQUEST_COMPOSING = 1,
    MBOX2_ADAPTIVE_READ_REQUEST_READY = 2,
    MBOX2_ADAPTIVE_READ_REQUEST_SUBMITTED = 3,
    MBOX2_ADAPTIVE_READ_REQUEST_COMPLETED = 4,
    MBOX2_ADAPTIVE_READ_REQUEST_FAILED = 5
} Mbox2AdaptiveReadRequestState;

typedef struct Mbox2AdaptiveReadFramePlan {
    uint16_t expectedSampleFrames;
    uint16_t requestBytes;
} Mbox2AdaptiveReadFramePlan;

typedef struct Mbox2AdaptiveReadRequestSlot {
    uint64_t generation;
    uint64_t requestId;
    Mbox2AdaptiveReadRequestState state;
    uint16_t expectedSampleFrames[MBOX2_ADAPTIVE_READ_FRAMES_PER_LIST];
    uint16_t requestBytes[MBOX2_ADAPTIVE_READ_FRAMES_PER_LIST];
    uint16_t actualBytes[MBOX2_ADAPTIVE_READ_FRAMES_PER_LIST];
    uint32_t frameStatus[MBOX2_ADAPTIVE_READ_FRAMES_PER_LIST];
    uint32_t transferStatus;
} Mbox2AdaptiveReadRequestSlot;

typedef struct Mbox2AdaptiveReadRequestPool {
    uint16_t capacity;
    uint16_t nextScanIndex;
    uint16_t inFlight;
    uint16_t maxInFlight;
    uint64_t generation;
    uint64_t nextRequestId;
    uint64_t submittedRequests;
    uint64_t completedRequests;
    uint64_t failedRequests;
    uint64_t shortFrames;
    uint64_t frameErrors;
} Mbox2AdaptiveReadRequestPool;

typedef enum Mbox2AdaptiveReadPoolResult {
    MBOX2_ADAPTIVE_READ_POOL_OK = 0,
    MBOX2_ADAPTIVE_READ_POOL_NO_SLOT = 1,
    MBOX2_ADAPTIVE_READ_POOL_INVALID = 2,
    MBOX2_ADAPTIVE_READ_POOL_STALE = 3,
    MBOX2_ADAPTIVE_READ_POOL_BUSY = 4,
    MBOX2_ADAPTIVE_READ_POOL_TRANSFER_FAILED = 5,
    MBOX2_ADAPTIVE_READ_POOL_ID_EXHAUSTED = 6
} Mbox2AdaptiveReadPoolResult;

static inline bool
Mbox2AdaptiveReadRequestPoolInit(
    Mbox2AdaptiveReadRequestPool *pool,
    Mbox2AdaptiveReadRequestSlot *slots,
    uint16_t capacity,
    uint64_t generation) {
    if (!pool || !slots || capacity == 0) {
        return false;
    }
    memset(pool, 0, sizeof(*pool));
    memset(slots, 0, sizeof(*slots) * capacity);
    pool->capacity = capacity;
    pool->maxInFlight = capacity;
    pool->generation = generation;
    pool->nextRequestId = 1;
    return true;
}

static inline bool
Mbox2AdaptiveReadRequestPoolSetMaxInFlight(
    Mbox2AdaptiveReadRequestPool *pool,
    uint16_t maxInFlight) {
    if (!pool || maxInFlight == 0 || maxInFlight > pool->capacity ||
        pool->inFlight > maxInFlight) {
        return false;
    }
    pool->maxInFlight = maxInFlight;
    return true;
}

static inline Mbox2AdaptiveReadPoolResult
Mbox2AdaptiveReadRequestPoolAcquire(
    Mbox2AdaptiveReadRequestPool *pool,
    Mbox2AdaptiveReadRequestSlot *slots,
    uint16_t *slotIndex,
    uint64_t *requestId) {
    if (!pool || !slots || !slotIndex || !requestId || pool->capacity == 0) {
        return MBOX2_ADAPTIVE_READ_POOL_INVALID;
    }
    if (pool->nextRequestId == UINT64_MAX) {
        return MBOX2_ADAPTIVE_READ_POOL_ID_EXHAUSTED;
    }

    for (uint16_t scanned = 0; scanned < pool->capacity; ++scanned) {
        const uint16_t index =
            (uint16_t)((pool->nextScanIndex + scanned) % pool->capacity);
        Mbox2AdaptiveReadRequestSlot *slot = &slots[index];
        if (slot->state != MBOX2_ADAPTIVE_READ_REQUEST_FREE) {
            continue;
        }

        memset(slot, 0, sizeof(*slot));
        slot->generation = pool->generation;
        slot->requestId = pool->nextRequestId++;
        slot->state = MBOX2_ADAPTIVE_READ_REQUEST_COMPOSING;
        pool->nextScanIndex =
            (uint16_t)((index + 1) % pool->capacity);
        *slotIndex = index;
        *requestId = slot->requestId;
        return MBOX2_ADAPTIVE_READ_POOL_OK;
    }
    return MBOX2_ADAPTIVE_READ_POOL_NO_SLOT;
}

static inline Mbox2AdaptiveReadPoolResult
Mbox2AdaptiveReadRequestPoolPublish(
    Mbox2AdaptiveReadRequestPool *pool,
    Mbox2AdaptiveReadRequestSlot *slots,
    uint16_t slotIndex,
    uint64_t requestId,
    const Mbox2AdaptiveReadFramePlan
        plan[MBOX2_ADAPTIVE_READ_FRAMES_PER_LIST]) {
    if (!pool || !slots || !plan || slotIndex >= pool->capacity) {
        return MBOX2_ADAPTIVE_READ_POOL_INVALID;
    }
    Mbox2AdaptiveReadRequestSlot *slot = &slots[slotIndex];
    if (slot->generation != pool->generation ||
        slot->requestId != requestId) {
        return MBOX2_ADAPTIVE_READ_POOL_STALE;
    }
    if (slot->state != MBOX2_ADAPTIVE_READ_REQUEST_COMPOSING) {
        return MBOX2_ADAPTIVE_READ_POOL_INVALID;
    }

    for (unsigned int i = 0; i < MBOX2_ADAPTIVE_READ_FRAMES_PER_LIST; ++i) {
        const uint16_t frames = plan[i].expectedSampleFrames;
        const uint32_t bytes =
            (uint32_t)frames * MBOX2_ADAPTIVE_READ_BYTES_PER_SAMPLE_FRAME;
        if (frames == 0 ||
            frames > MBOX2_ADAPTIVE_READ_MAX_SAMPLE_FRAMES_PER_USB_FRAME ||
            bytes != plan[i].requestBytes ||
            bytes > MBOX2_ADAPTIVE_READ_MAX_PACKET_BYTES) {
            return MBOX2_ADAPTIVE_READ_POOL_INVALID;
        }
    }

    for (unsigned int i = 0; i < MBOX2_ADAPTIVE_READ_FRAMES_PER_LIST; ++i) {
        slot->expectedSampleFrames[i] = plan[i].expectedSampleFrames;
        slot->requestBytes[i] = plan[i].requestBytes;
    }
    slot->state = MBOX2_ADAPTIVE_READ_REQUEST_READY;
    return MBOX2_ADAPTIVE_READ_POOL_OK;
}

static inline Mbox2AdaptiveReadPoolResult
Mbox2AdaptiveReadRequestPoolMarkSubmitted(
    Mbox2AdaptiveReadRequestPool *pool,
    Mbox2AdaptiveReadRequestSlot *slots,
    uint16_t slotIndex,
    uint64_t requestId) {
    if (!pool || !slots || slotIndex >= pool->capacity) {
        return MBOX2_ADAPTIVE_READ_POOL_INVALID;
    }
    Mbox2AdaptiveReadRequestSlot *slot = &slots[slotIndex];
    if (slot->generation != pool->generation ||
        slot->requestId != requestId) {
        return MBOX2_ADAPTIVE_READ_POOL_STALE;
    }
    if (slot->state != MBOX2_ADAPTIVE_READ_REQUEST_READY) {
        return MBOX2_ADAPTIVE_READ_POOL_INVALID;
    }
    if (pool->inFlight >= pool->maxInFlight) {
        return MBOX2_ADAPTIVE_READ_POOL_BUSY;
    }
    slot->state = MBOX2_ADAPTIVE_READ_REQUEST_SUBMITTED;
    ++pool->inFlight;
    ++pool->submittedRequests;
    return MBOX2_ADAPTIVE_READ_POOL_OK;
}

static inline Mbox2AdaptiveReadPoolResult
Mbox2AdaptiveReadRequestPoolComplete(
    Mbox2AdaptiveReadRequestPool *pool,
    Mbox2AdaptiveReadRequestSlot *slots,
    uint16_t slotIndex,
    uint64_t requestId,
    uint64_t generation,
    uint32_t transferStatus,
    const uint16_t actualBytes[MBOX2_ADAPTIVE_READ_FRAMES_PER_LIST],
    const uint32_t frameStatus[MBOX2_ADAPTIVE_READ_FRAMES_PER_LIST]) {
    if (!pool || !slots || slotIndex >= pool->capacity ||
        (transferStatus == 0 && (!actualBytes || !frameStatus))) {
        return MBOX2_ADAPTIVE_READ_POOL_INVALID;
    }
    Mbox2AdaptiveReadRequestSlot *slot = &slots[slotIndex];
    if (generation != pool->generation ||
        slot->generation != generation ||
        slot->requestId != requestId) {
        return MBOX2_ADAPTIVE_READ_POOL_STALE;
    }
    if (slot->state != MBOX2_ADAPTIVE_READ_REQUEST_SUBMITTED ||
        pool->inFlight == 0) {
        return MBOX2_ADAPTIVE_READ_POOL_INVALID;
    }

    slot->transferStatus = transferStatus;
    if (transferStatus != 0) {
        --pool->inFlight;
        ++pool->failedRequests;
        slot->state = MBOX2_ADAPTIVE_READ_REQUEST_FAILED;
        return MBOX2_ADAPTIVE_READ_POOL_TRANSFER_FAILED;
    }

    for (unsigned int i = 0; i < MBOX2_ADAPTIVE_READ_FRAMES_PER_LIST; ++i) {
        if (actualBytes[i] > slot->requestBytes[i]) {
            // The callback has completed, so this request is no longer in
            // flight even though its result is malformed. Retire it rather
            // than permanently consuming an in-flight slot.
            --pool->inFlight;
            ++pool->failedRequests;
            slot->state = MBOX2_ADAPTIVE_READ_REQUEST_FAILED;
            return MBOX2_ADAPTIVE_READ_POOL_INVALID;
        }
    }

    for (unsigned int i = 0; i < MBOX2_ADAPTIVE_READ_FRAMES_PER_LIST; ++i) {
        slot->actualBytes[i] = actualBytes[i];
        slot->frameStatus[i] = frameStatus[i];
        if (actualBytes[i] != slot->requestBytes[i]) {
            ++pool->shortFrames;
        }
        if (frameStatus[i] != 0) {
            ++pool->frameErrors;
        }
    }

    --pool->inFlight;
    ++pool->completedRequests;
    slot->state = MBOX2_ADAPTIVE_READ_REQUEST_COMPLETED;
    return MBOX2_ADAPTIVE_READ_POOL_OK;
}

static inline Mbox2AdaptiveReadPoolResult
Mbox2AdaptiveReadRequestPoolCancel(
    Mbox2AdaptiveReadRequestPool *pool,
    Mbox2AdaptiveReadRequestSlot *slots,
    uint16_t slotIndex,
    uint64_t requestId) {
    if (!pool || !slots || slotIndex >= pool->capacity) {
        return MBOX2_ADAPTIVE_READ_POOL_INVALID;
    }
    Mbox2AdaptiveReadRequestSlot *slot = &slots[slotIndex];
    if (slot->generation != pool->generation ||
        slot->requestId != requestId) {
        return MBOX2_ADAPTIVE_READ_POOL_STALE;
    }
    if (slot->state == MBOX2_ADAPTIVE_READ_REQUEST_SUBMITTED) {
        return MBOX2_ADAPTIVE_READ_POOL_BUSY;
    }
    if (slot->state != MBOX2_ADAPTIVE_READ_REQUEST_COMPOSING &&
        slot->state != MBOX2_ADAPTIVE_READ_REQUEST_READY) {
        return MBOX2_ADAPTIVE_READ_POOL_INVALID;
    }
    slot->state = MBOX2_ADAPTIVE_READ_REQUEST_FREE;
    return MBOX2_ADAPTIVE_READ_POOL_OK;
}

static inline Mbox2AdaptiveReadPoolResult
Mbox2AdaptiveReadRequestPoolRelease(
    Mbox2AdaptiveReadRequestPool *pool,
    Mbox2AdaptiveReadRequestSlot *slots,
    uint16_t slotIndex,
    uint64_t requestId) {
    if (!pool || !slots || slotIndex >= pool->capacity) {
        return MBOX2_ADAPTIVE_READ_POOL_INVALID;
    }
    Mbox2AdaptiveReadRequestSlot *slot = &slots[slotIndex];
    if (slot->generation != pool->generation ||
        slot->requestId != requestId) {
        return MBOX2_ADAPTIVE_READ_POOL_STALE;
    }
    if (slot->state != MBOX2_ADAPTIVE_READ_REQUEST_COMPLETED &&
        slot->state != MBOX2_ADAPTIVE_READ_REQUEST_FAILED) {
        return MBOX2_ADAPTIVE_READ_POOL_BUSY;
    }
    memset(slot, 0, sizeof(*slot));
    slot->state = MBOX2_ADAPTIVE_READ_REQUEST_FREE;
    return MBOX2_ADAPTIVE_READ_POOL_OK;
}
