#include "mbox2/adaptive_read_request_pool.h"

#include <assert.h>
#include <stdint.h>

int main(void) {
    Mbox2AdaptiveReadRequestPool pool;
    Mbox2AdaptiveReadRequestSlot slots[3];
    assert(Mbox2AdaptiveReadRequestPoolInit(&pool, slots, 3, 41));
    assert(pool.capacity == 3);
    assert(pool.inFlight == 0);
    assert(pool.maxInFlight == 3);
    assert(!Mbox2AdaptiveReadRequestPoolSetMaxInFlight(&pool, 0));
    assert(Mbox2AdaptiveReadRequestPoolSetMaxInFlight(&pool, 1));

    uint16_t index = UINT16_MAX;
    uint64_t requestId = 0;
    assert(Mbox2AdaptiveReadRequestPoolAcquire(
        &pool, slots, &index, &requestId) == MBOX2_ADAPTIVE_READ_POOL_OK);
    assert(index == 0);
    assert(slots[index].state == MBOX2_ADAPTIVE_READ_REQUEST_COMPOSING);

    const Mbox2AdaptiveReadFramePlan plan[2] = {
        {44, 264}, {45, 270}
    };
    assert(Mbox2AdaptiveReadRequestPoolPublish(
        &pool, slots, index, requestId, plan) == MBOX2_ADAPTIVE_READ_POOL_OK);
    assert(Mbox2AdaptiveReadRequestPoolMarkSubmitted(
        &pool, slots, index, requestId) == MBOX2_ADAPTIVE_READ_POOL_OK);
    assert(pool.inFlight == 1);

    // A submitted request cannot be cancelled or reused before completion.
    assert(Mbox2AdaptiveReadRequestPoolCancel(
        &pool, slots, index, requestId) == MBOX2_ADAPTIVE_READ_POOL_BUSY);
    uint16_t blockedIndex = 99;
    uint64_t blockedId = 99;
    assert(Mbox2AdaptiveReadRequestPoolAcquire(
        &pool, slots, &blockedIndex, &blockedId) == MBOX2_ADAPTIVE_READ_POOL_OK);
    assert(Mbox2AdaptiveReadRequestPoolPublish(
        &pool, slots, blockedIndex, blockedId, plan) == MBOX2_ADAPTIVE_READ_POOL_OK);
    assert(Mbox2AdaptiveReadRequestPoolMarkSubmitted(
        &pool, slots, blockedIndex, blockedId) == MBOX2_ADAPTIVE_READ_POOL_BUSY);

    const uint16_t actual[2] = {264, 252};
    const uint32_t frameStatus[2] = {0, 0};
    assert(Mbox2AdaptiveReadRequestPoolComplete(
        &pool, slots, index, requestId, 41, 0, actual, frameStatus) ==
        MBOX2_ADAPTIVE_READ_POOL_OK);
    assert(pool.inFlight == 0);
    assert(pool.completedRequests == 1);
    assert(pool.shortFrames == 1);
    assert(slots[index].state == MBOX2_ADAPTIVE_READ_REQUEST_COMPLETED);
    assert(slots[index].actualBytes[1] == 252);
    assert(slots[index].expectedSampleFrames[1] == 45);

    assert(Mbox2AdaptiveReadRequestPoolRelease(
        &pool, slots, index, requestId) == MBOX2_ADAPTIVE_READ_POOL_OK);
    assert(slots[index].state == MBOX2_ADAPTIVE_READ_REQUEST_FREE);

    // Per-frame errors are retained, not conflated with aggregate submission
    // failure; the capture adapter can zero-fill that frame and keep cadence.
    assert(Mbox2AdaptiveReadRequestPoolAcquire(
        &pool, slots, &index, &requestId) == MBOX2_ADAPTIVE_READ_POOL_OK);
    const Mbox2AdaptiveReadFramePlan at48k[2] = {
        {48, 288}, {48, 288}
    };
    assert(Mbox2AdaptiveReadRequestPoolPublish(
        &pool, slots, index, requestId, at48k) == MBOX2_ADAPTIVE_READ_POOL_OK);
    assert(Mbox2AdaptiveReadRequestPoolMarkSubmitted(
        &pool, slots, index, requestId) == MBOX2_ADAPTIVE_READ_POOL_OK);
    const uint16_t full[2] = {288, 288};
    const uint32_t oneFrameError[2] = {0, 0xE00002D5u};
    assert(Mbox2AdaptiveReadRequestPoolComplete(
        &pool, slots, index, requestId, 41, 0, full, oneFrameError) ==
        MBOX2_ADAPTIVE_READ_POOL_OK);
    assert(pool.frameErrors == 1);
    assert(slots[index].frameStatus[1] == 0xE00002D5u);
    assert(Mbox2AdaptiveReadRequestPoolRelease(
        &pool, slots, index, requestId) == MBOX2_ADAPTIVE_READ_POOL_OK);

    // Aggregate transfer failure is a separate terminal state.
    assert(Mbox2AdaptiveReadRequestPoolAcquire(
        &pool, slots, &index, &requestId) == MBOX2_ADAPTIVE_READ_POOL_OK);
    assert(Mbox2AdaptiveReadRequestPoolPublish(
        &pool, slots, index, requestId, at48k) == MBOX2_ADAPTIVE_READ_POOL_OK);
    assert(Mbox2AdaptiveReadRequestPoolMarkSubmitted(
        &pool, slots, index, requestId) == MBOX2_ADAPTIVE_READ_POOL_OK);
    assert(Mbox2AdaptiveReadRequestPoolComplete(
        &pool, slots, index, requestId, 41, 5, 0, 0) ==
        MBOX2_ADAPTIVE_READ_POOL_TRANSFER_FAILED);
    assert(pool.inFlight == 0);
    assert(pool.failedRequests == 1);
    assert(slots[index].state == MBOX2_ADAPTIVE_READ_REQUEST_FAILED);
    assert(Mbox2AdaptiveReadRequestPoolRelease(
        &pool, slots, index, requestId) == MBOX2_ADAPTIVE_READ_POOL_OK);

    // A malformed over-length completion retires the completed request
    // instead of leaking one unit of in-flight capacity.
    assert(Mbox2AdaptiveReadRequestPoolAcquire(
        &pool, slots, &index, &requestId) == MBOX2_ADAPTIVE_READ_POOL_OK);
    assert(Mbox2AdaptiveReadRequestPoolPublish(
        &pool, slots, index, requestId, at48k) == MBOX2_ADAPTIVE_READ_POOL_OK);
    assert(Mbox2AdaptiveReadRequestPoolMarkSubmitted(
        &pool, slots, index, requestId) == MBOX2_ADAPTIVE_READ_POOL_OK);
    const uint16_t overLength[2] = {289, 288};
    assert(Mbox2AdaptiveReadRequestPoolComplete(
        &pool, slots, index, requestId, 41, 0, overLength, frameStatus) ==
        MBOX2_ADAPTIVE_READ_POOL_INVALID);
    assert(pool.inFlight == 0);
    assert(slots[index].state == MBOX2_ADAPTIVE_READ_REQUEST_FAILED);
    assert(Mbox2AdaptiveReadRequestPoolRelease(
        &pool, slots, index, requestId) == MBOX2_ADAPTIVE_READ_POOL_OK);

    // An old completion cannot mutate a request after a generation change.
    assert(Mbox2AdaptiveReadRequestPoolAcquire(
        &pool, slots, &index, &requestId) == MBOX2_ADAPTIVE_READ_POOL_OK);
    assert(Mbox2AdaptiveReadRequestPoolPublish(
        &pool, slots, index, requestId, at48k) == MBOX2_ADAPTIVE_READ_POOL_OK);
    assert(Mbox2AdaptiveReadRequestPoolMarkSubmitted(
        &pool, slots, index, requestId) == MBOX2_ADAPTIVE_READ_POOL_OK);
    assert(Mbox2AdaptiveReadRequestPoolComplete(
        &pool, slots, index, requestId, 40, 0, full, frameStatus) ==
        MBOX2_ADAPTIVE_READ_POOL_STALE);
    assert(pool.inFlight == 1);

    // Reconfiguration is deliberately not provided: the owner must drain all
    // submitted requests before reinitialising this storage for a new epoch.
    return 0;
}
