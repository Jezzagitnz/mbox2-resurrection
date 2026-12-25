#pragma once

/*
 * Fixed, non-blocking pool for original-style AsyncWrite requests.
 *
 * Original AsyncWrite::FinalizeBuffers allocates 100 request descriptors,
 * 100 completion records and a 400-entry frame ring: 100 requests x 4 frames.
 * Each request buffer is 4 x 294 bytes (1176 bytes), because the 296-byte
 * endpoint maximum is rounded down to a whole six-byte S24 stereo frame.
 *
 * All state transitions are serialized on the USB engine's control/event
 * thread. A USB completion callback should enqueue a completion record; it
 * must not call this pool from a HAL real-time callback.
 */

#include "mbox2/async_write_batch.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define MBOX2_ASYNC_WRITE_REQUEST_POOL_MAX 100

typedef enum Mbox2AsyncWriteRequestState {
    MBOX2_ASYNC_WRITE_REQUEST_FREE = 0,
    MBOX2_ASYNC_WRITE_REQUEST_COMPOSING = 1,
    MBOX2_ASYNC_WRITE_REQUEST_READY = 2,
    MBOX2_ASYNC_WRITE_REQUEST_SUBMITTED = 3,
    MBOX2_ASYNC_WRITE_REQUEST_COMPLETED = 4,
    MBOX2_ASYNC_WRITE_REQUEST_FAILED = 5
} Mbox2AsyncWriteRequestState;

typedef struct Mbox2AsyncWriteRequestSlot {
    uint32_t generation;
    Mbox2AsyncWriteRequestState state;
    uint64_t requestId;
    Mbox2AsyncWriteBatch batch;
    uint16_t actualBytes[MBOX2_ASYNC_WRITE_FRAMES_PER_LIST];
    uint32_t transferStatus;
} Mbox2AsyncWriteRequestSlot;

typedef struct Mbox2AsyncWriteRequestPool {
    uint16_t capacity;
    uint16_t nextScanIndex;
    uint16_t inFlight;
    uint16_t maxInFlight;
    uint32_t generation;
    uint64_t nextRequestId;
    uint64_t submittedRequests;
    uint64_t completedRequests;
    uint64_t failedRequests;
    uint64_t shortFrames;
} Mbox2AsyncWriteRequestPool;

typedef enum Mbox2AsyncWriteRequestPoolResult {
    MBOX2_ASYNC_WRITE_POOL_OK = 0,
    MBOX2_ASYNC_WRITE_POOL_NO_SLOT = 1,
    MBOX2_ASYNC_WRITE_POOL_INVALID = 2,
    MBOX2_ASYNC_WRITE_POOL_STALE = 3,
    MBOX2_ASYNC_WRITE_POOL_BUSY = 4,
    MBOX2_ASYNC_WRITE_POOL_TRANSFER_FAILED = 5,
    MBOX2_ASYNC_WRITE_POOL_ID_EXHAUSTED = 6
} Mbox2AsyncWriteRequestPoolResult;

static inline bool
Mbox2AsyncWriteRequestPoolInit(Mbox2AsyncWriteRequestPool *pool,
                               Mbox2AsyncWriteRequestSlot *slots,
                               uint16_t capacity,
                               uint32_t generation) {
    if (!pool || !slots || capacity == 0 ||
        capacity > MBOX2_ASYNC_WRITE_REQUEST_POOL_MAX) {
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
Mbox2AsyncWriteRequestPoolSetMaxInFlight(Mbox2AsyncWriteRequestPool *pool,
                                         uint16_t maxInFlight) {
    if (!pool || maxInFlight == 0 || maxInFlight > pool->capacity ||
        pool->inFlight > maxInFlight) {
        return false;
    }
    pool->maxInFlight = maxInFlight;
    return true;
}

/*
 * Advance the pool to a new USB/stream generation without reusing storage
 * still owned by submitted asynchronous USB requests.
 *
 * Non-submitted slots are discarded immediately. Submitted slots retain
 * their request buffers and remain unavailable until their old-generation
 * completion arrives. That completion is retired by Complete() as STALE,
 * decrementing inFlight and freeing the slot only after the USB callback has
 * returned ownership.
 *
 * Call on the serialized engine control/event thread after beginning stream
 * teardown. This does not cancel USB requests; the transport layer must still
 * cancel or drain them and deliver their completion callbacks.
 */
static inline Mbox2AsyncWriteRequestPoolResult
Mbox2AsyncWriteRequestPoolAdvanceGeneration(
    Mbox2AsyncWriteRequestPool *pool,
    Mbox2AsyncWriteRequestSlot *slots,
    uint32_t newGeneration) {
    if (!pool || !slots || pool->capacity == 0 ||
        pool->capacity > MBOX2_ASYNC_WRITE_REQUEST_POOL_MAX ||
        newGeneration == pool->generation) {
        return MBOX2_ASYNC_WRITE_POOL_INVALID;
    }

    uint16_t submitted = 0;
    for (uint16_t i = 0; i < pool->capacity; ++i) {
        const Mbox2AsyncWriteRequestState state = slots[i].state;
        if (state == MBOX2_ASYNC_WRITE_REQUEST_SUBMITTED) {
            ++submitted;
        } else if (state < MBOX2_ASYNC_WRITE_REQUEST_FREE ||
                   state > MBOX2_ASYNC_WRITE_REQUEST_FAILED) {
            return MBOX2_ASYNC_WRITE_POOL_INVALID;
        }
    }
    if (submitted != pool->inFlight) {
        return MBOX2_ASYNC_WRITE_POOL_INVALID;
    }

    for (uint16_t i = 0; i < pool->capacity; ++i) {
        Mbox2AsyncWriteRequestSlot *slot = &slots[i];
        if (slot->state == MBOX2_ASYNC_WRITE_REQUEST_SUBMITTED) {
            continue;
        }
        memset(slot, 0, sizeof(*slot));
    }

    pool->generation = newGeneration;
    pool->nextScanIndex = 0;
    return MBOX2_ASYNC_WRITE_POOL_OK;
}

static inline Mbox2AsyncWriteRequestPoolResult
Mbox2AsyncWriteRequestPoolAcquire(Mbox2AsyncWriteRequestPool *pool,
                                  Mbox2AsyncWriteRequestSlot *slots,
                                  uint16_t *slotIndex,
                                  uint64_t *requestId) {
    if (!pool || !slots || !slotIndex || !requestId ||
        pool->capacity == 0 ||
        pool->capacity > MBOX2_ASYNC_WRITE_REQUEST_POOL_MAX) {
        return MBOX2_ASYNC_WRITE_POOL_INVALID;
    }
    if (pool->nextRequestId == UINT64_MAX) {
        return MBOX2_ASYNC_WRITE_POOL_ID_EXHAUSTED;
    }

    for (uint16_t scanned = 0; scanned < pool->capacity; ++scanned) {
        const uint16_t index =
            (uint16_t)((pool->nextScanIndex + scanned) % pool->capacity);
        Mbox2AsyncWriteRequestSlot *slot = &slots[index];
        if (slot->state != MBOX2_ASYNC_WRITE_REQUEST_FREE) {
            continue;
        }

        slot->generation = pool->generation;
        slot->requestId = pool->nextRequestId++;
        slot->state = MBOX2_ASYNC_WRITE_REQUEST_COMPOSING;
        memset(&slot->batch, 0, sizeof(slot->batch));
        memset(slot->actualBytes, 0, sizeof(slot->actualBytes));
        slot->transferStatus = 0;
        pool->nextScanIndex =
            (uint16_t)((index + 1) % pool->capacity);
        *slotIndex = index;
        *requestId = slot->requestId;
        return MBOX2_ASYNC_WRITE_POOL_OK;
    }
    return MBOX2_ASYNC_WRITE_POOL_NO_SLOT;
}

static inline Mbox2AsyncWriteRequestPoolResult
Mbox2AsyncWriteRequestPoolPublish(Mbox2AsyncWriteRequestPool *pool,
                                  Mbox2AsyncWriteRequestSlot *slots,
                                  uint16_t slotIndex,
                                  uint64_t requestId,
                                  const Mbox2AsyncWriteBatch *batch) {
    if (!pool || !slots || !batch || slotIndex >= pool->capacity) {
        return MBOX2_ASYNC_WRITE_POOL_INVALID;
    }
    Mbox2AsyncWriteRequestSlot *slot = &slots[slotIndex];
    if (slot->generation != pool->generation ||
        slot->requestId != requestId) {
        return MBOX2_ASYNC_WRITE_POOL_STALE;
    }
    if (slot->state != MBOX2_ASYNC_WRITE_REQUEST_COMPOSING ||
        batch->nextSampleTime <= batch->firstSampleTime) {
        return MBOX2_ASYNC_WRITE_POOL_INVALID;
    }

    for (unsigned int i = 0; i < MBOX2_ASYNC_WRITE_FRAMES_PER_LIST; ++i) {
        const Mbox2AsyncWritePacket *packet = &batch->packets[i];
        if (packet->sampleFrames == 0 ||
            packet->requestBytes !=
                packet->sampleFrames * MBOX2_PACKED_S24_STEREO_FRAME_BYTES ||
            packet->requestBytes > MBOX2_ASYNC_WRITE_MAX_PACKET_BYTES) {
            return MBOX2_ASYNC_WRITE_POOL_INVALID;
        }
    }

    slot->batch = *batch;
    slot->state = MBOX2_ASYNC_WRITE_REQUEST_READY;
    return MBOX2_ASYNC_WRITE_POOL_OK;
}

static inline Mbox2AsyncWriteRequestPoolResult
Mbox2AsyncWriteRequestPoolMarkSubmitted(Mbox2AsyncWriteRequestPool *pool,
                                        Mbox2AsyncWriteRequestSlot *slots,
                                        uint16_t slotIndex,
                                        uint64_t requestId) {
    if (!pool || !slots || slotIndex >= pool->capacity) {
        return MBOX2_ASYNC_WRITE_POOL_INVALID;
    }
    Mbox2AsyncWriteRequestSlot *slot = &slots[slotIndex];
    if (slot->generation != pool->generation ||
        slot->requestId != requestId) {
        return MBOX2_ASYNC_WRITE_POOL_STALE;
    }
    if (slot->state != MBOX2_ASYNC_WRITE_REQUEST_READY) {
        return MBOX2_ASYNC_WRITE_POOL_INVALID;
    }
    if (pool->inFlight >= pool->maxInFlight) {
        return MBOX2_ASYNC_WRITE_POOL_BUSY;
    }
    slot->state = MBOX2_ASYNC_WRITE_REQUEST_SUBMITTED;
    ++pool->inFlight;
    ++pool->submittedRequests;
    return MBOX2_ASYNC_WRITE_POOL_OK;
}

static inline Mbox2AsyncWriteRequestPoolResult
Mbox2AsyncWriteRequestPoolComplete(
    Mbox2AsyncWriteRequestPool *pool,
    Mbox2AsyncWriteRequestSlot *slots,
    uint16_t slotIndex,
    uint64_t requestId,
    uint32_t generation,
    uint32_t transferStatus,
    const uint16_t actualBytes[MBOX2_ASYNC_WRITE_FRAMES_PER_LIST]) {
    if (!pool || !slots || slotIndex >= pool->capacity ||
        (transferStatus == 0 && !actualBytes)) {
        return MBOX2_ASYNC_WRITE_POOL_INVALID;
    }
    Mbox2AsyncWriteRequestSlot *slot = &slots[slotIndex];
    if (slot->generation != generation ||
        slot->requestId != requestId) {
        return MBOX2_ASYNC_WRITE_POOL_STALE;
    }
    if (slot->state != MBOX2_ASYNC_WRITE_REQUEST_SUBMITTED ||
        pool->inFlight == 0) {
        return MBOX2_ASYNC_WRITE_POOL_INVALID;
    }

    if (generation != pool->generation) {
        /*
         * This callback belongs to a retired generation. The request buffer
         * remained reserved until this completion arrived, so it is now safe
         * to release without publishing old audio into the new stream.
         */
        --pool->inFlight;
        memset(slot, 0, sizeof(*slot));
        return MBOX2_ASYNC_WRITE_POOL_STALE;
    }

    slot->transferStatus = transferStatus;
    bool success = transferStatus == 0;
    if (success) {
        for (unsigned int i = 0; i < MBOX2_ASYNC_WRITE_FRAMES_PER_LIST; ++i) {
            slot->actualBytes[i] = actualBytes[i];
            if (actualBytes[i] != slot->batch.packets[i].requestBytes) {
                success = false;
                ++pool->shortFrames;
            }
        }
    }

    --pool->inFlight;
    if (success) {
        slot->state = MBOX2_ASYNC_WRITE_REQUEST_COMPLETED;
        ++pool->completedRequests;
        return MBOX2_ASYNC_WRITE_POOL_OK;
    }

    slot->state = MBOX2_ASYNC_WRITE_REQUEST_FAILED;
    ++pool->failedRequests;
    return MBOX2_ASYNC_WRITE_POOL_TRANSFER_FAILED;
}

static inline Mbox2AsyncWriteRequestPoolResult
Mbox2AsyncWriteRequestPoolCancel(Mbox2AsyncWriteRequestPool *pool,
                                 Mbox2AsyncWriteRequestSlot *slots,
                                 uint16_t slotIndex,
                                 uint64_t requestId) {
    if (!pool || !slots || slotIndex >= pool->capacity) {
        return MBOX2_ASYNC_WRITE_POOL_INVALID;
    }
    Mbox2AsyncWriteRequestSlot *slot = &slots[slotIndex];
    if (slot->generation != pool->generation ||
        slot->requestId != requestId) {
        return MBOX2_ASYNC_WRITE_POOL_STALE;
    }
    if (slot->state == MBOX2_ASYNC_WRITE_REQUEST_SUBMITTED) {
        return MBOX2_ASYNC_WRITE_POOL_BUSY;
    }
    if (slot->state != MBOX2_ASYNC_WRITE_REQUEST_COMPOSING &&
        slot->state != MBOX2_ASYNC_WRITE_REQUEST_READY) {
        return MBOX2_ASYNC_WRITE_POOL_INVALID;
    }
    slot->state = MBOX2_ASYNC_WRITE_REQUEST_FREE;
    return MBOX2_ASYNC_WRITE_POOL_OK;
}

static inline Mbox2AsyncWriteRequestPoolResult
Mbox2AsyncWriteRequestPoolRelease(Mbox2AsyncWriteRequestPool *pool,
                                  Mbox2AsyncWriteRequestSlot *slots,
                                  uint16_t slotIndex,
                                  uint64_t requestId) {
    if (!pool || !slots || slotIndex >= pool->capacity) {
        return MBOX2_ASYNC_WRITE_POOL_INVALID;
    }
    Mbox2AsyncWriteRequestSlot *slot = &slots[slotIndex];
    if (slot->generation != pool->generation ||
        slot->requestId != requestId) {
        return MBOX2_ASYNC_WRITE_POOL_STALE;
    }
    if (slot->state != MBOX2_ASYNC_WRITE_REQUEST_COMPLETED &&
        slot->state != MBOX2_ASYNC_WRITE_REQUEST_FAILED) {
        return MBOX2_ASYNC_WRITE_POOL_BUSY;
    }
    slot->state = MBOX2_ASYNC_WRITE_REQUEST_FREE;
    memset(&slot->batch, 0, sizeof(slot->batch));
    return MBOX2_ASYNC_WRITE_POOL_OK;
}
