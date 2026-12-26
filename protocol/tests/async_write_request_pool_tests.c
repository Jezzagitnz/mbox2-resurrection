#include "mbox2/async_write_request_pool.h"

#include <assert.h>
#include <stdint.h>

static Mbox2AsyncWriteBatch make_batch(void) {
    Mbox2AsyncWriteBatch batch = {0};
    batch.firstSampleTime = 0;
    batch.nextSampleTime = 192;
    for (unsigned int i = 0; i < MBOX2_ASYNC_WRITE_FRAMES_PER_LIST; ++i) {
        batch.packets[i].sampleFrames = 48;
        batch.packets[i].requestBytes = 288;
    }
    return batch;
}

int main(void) {
    Mbox2AsyncWriteRequestPool pool;
    Mbox2AsyncWriteRequestSlot slots[MBOX2_ASYNC_WRITE_REQUEST_POOL_MAX];
    assert(Mbox2AsyncWriteRequestPoolInit(&pool, slots, 100, 7));
    assert(pool.capacity == 100);

    const Mbox2AsyncWriteBatch batch = make_batch();
    uint16_t index = UINT16_MAX;
    uint64_t requestId = 0;
    assert(Mbox2AsyncWriteRequestPoolAcquire(
        &pool, slots, &index, &requestId) == MBOX2_ASYNC_WRITE_POOL_OK);
    assert(index == 0 && requestId == 1);
    assert(slots[index].state == MBOX2_ASYNC_WRITE_REQUEST_COMPOSING);
    assert(Mbox2AsyncWriteRequestPoolPublish(
        &pool, slots, index, requestId, &batch) == MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolMarkSubmitted(
        &pool, slots, index, requestId) == MBOX2_ASYNC_WRITE_POOL_OK);
    assert(pool.inFlight == 1 && pool.submittedRequests == 1);

    const uint16_t fullBytes[4] = {288, 288, 288, 288};
    assert(Mbox2AsyncWriteRequestPoolComplete(
        &pool, slots, index, requestId, 7, 0, fullBytes) ==
        MBOX2_ASYNC_WRITE_POOL_OK);
    assert(pool.inFlight == 0 && pool.completedRequests == 1);
    assert(slots[index].state == MBOX2_ASYNC_WRITE_REQUEST_COMPLETED);
    assert(Mbox2AsyncWriteRequestPoolRelease(
        &pool, slots, index, requestId) == MBOX2_ASYNC_WRITE_POOL_OK);

    // A short isochronous frame fails the entire four-frame request.
    assert(Mbox2AsyncWriteRequestPoolAcquire(
        &pool, slots, &index, &requestId) == MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolPublish(
        &pool, slots, index, requestId, &batch) == MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolMarkSubmitted(
        &pool, slots, index, requestId) == MBOX2_ASYNC_WRITE_POOL_OK);
    const uint16_t shortBytes[4] = {288, 288, 287, 288};
    assert(Mbox2AsyncWriteRequestPoolComplete(
        &pool, slots, index, requestId, 7, 0, shortBytes) ==
        MBOX2_ASYNC_WRITE_POOL_TRANSFER_FAILED);
    assert(pool.inFlight == 0 && pool.failedRequests == 1);
    assert(pool.shortFrames == 1);
    assert(Mbox2AsyncWriteRequestPoolRelease(
        &pool, slots, index, requestId) == MBOX2_ASYNC_WRITE_POOL_OK);

    // A transport error is recorded even when no per-frame byte counts exist.
    assert(Mbox2AsyncWriteRequestPoolAcquire(
        &pool, slots, &index, &requestId) == MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolPublish(
        &pool, slots, index, requestId, &batch) == MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolMarkSubmitted(
        &pool, slots, index, requestId) == MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolComplete(
        &pool, slots, index, requestId, 7, UINT32_C(0xe00002f0), 0) ==
        MBOX2_ASYNC_WRITE_POOL_TRANSFER_FAILED);
    assert(pool.failedRequests == 2 && pool.inFlight == 0);
    assert(Mbox2AsyncWriteRequestPoolRelease(
        &pool, slots, index, requestId) == MBOX2_ASYNC_WRITE_POOL_OK);

    // A stale completion cannot release or mutate a live request slot.
    assert(Mbox2AsyncWriteRequestPoolAcquire(
        &pool, slots, &index, &requestId) == MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolPublish(
        &pool, slots, index, requestId, &batch) == MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolMarkSubmitted(
        &pool, slots, index, requestId) == MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolComplete(
        &pool, slots, index, requestId, 8, 0, fullBytes) ==
        MBOX2_ASYNC_WRITE_POOL_STALE);
    assert(pool.inFlight == 1 &&
           slots[index].state == MBOX2_ASYNC_WRITE_REQUEST_SUBMITTED);
    assert(Mbox2AsyncWriteRequestPoolComplete(
        &pool, slots, index, requestId, 7, 0, fullBytes) ==
        MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolRelease(
        &pool, slots, index, requestId) == MBOX2_ASYNC_WRITE_POOL_OK);

    // Invalid composition can be cancelled; submitted requests cannot.
    assert(Mbox2AsyncWriteRequestPoolAcquire(
        &pool, slots, &index, &requestId) == MBOX2_ASYNC_WRITE_POOL_OK);
    Mbox2AsyncWriteBatch invalid = batch;
    invalid.packets[0].requestBytes = 294;
    assert(Mbox2AsyncWriteRequestPoolPublish(
        &pool, slots, index, requestId, &invalid) ==
        MBOX2_ASYNC_WRITE_POOL_INVALID);
    assert(Mbox2AsyncWriteRequestPoolCancel(
        &pool, slots, index, requestId) == MBOX2_ASYNC_WRITE_POOL_OK);

    // Pool exhaustion is non-blocking and explicit.
    Mbox2AsyncWriteRequestPool smallPool;
    Mbox2AsyncWriteRequestSlot smallSlots[2];
    assert(Mbox2AsyncWriteRequestPoolInit(&smallPool, smallSlots, 2, 1));
    uint16_t a = 0, b = 0, c = 0;
    uint64_t aid = 0, bid = 0, cid = 0;
    assert(Mbox2AsyncWriteRequestPoolAcquire(
        &smallPool, smallSlots, &a, &aid) == MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolAcquire(
        &smallPool, smallSlots, &b, &bid) == MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolAcquire(
        &smallPool, smallSlots, &c, &cid) == MBOX2_ASYNC_WRITE_POOL_NO_SLOT);
    assert(Mbox2AsyncWriteRequestPoolCancel(
        &smallPool, smallSlots, a, aid) == MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolCancel(
        &smallPool, smallSlots, b, bid) == MBOX2_ASYNC_WRITE_POOL_OK);

    // Pool capacity and maximum in-flight USB requests are separate knobs.
    Mbox2AsyncWriteRequestPool limitedPool;
    Mbox2AsyncWriteRequestSlot limitedSlots[3];
    assert(Mbox2AsyncWriteRequestPoolInit(
        &limitedPool, limitedSlots, 3, 2));
    assert(Mbox2AsyncWriteRequestPoolSetMaxInFlight(&limitedPool, 1));
    uint16_t first = 0, second = 0;
    uint64_t firstId = 0, secondId = 0;
    assert(Mbox2AsyncWriteRequestPoolAcquire(
        &limitedPool, limitedSlots, &first, &firstId) ==
        MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolAcquire(
        &limitedPool, limitedSlots, &second, &secondId) ==
        MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolPublish(
        &limitedPool, limitedSlots, first, firstId, &batch) ==
        MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolPublish(
        &limitedPool, limitedSlots, second, secondId, &batch) ==
        MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolMarkSubmitted(
        &limitedPool, limitedSlots, first, firstId) ==
        MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolMarkSubmitted(
        &limitedPool, limitedSlots, second, secondId) ==
        MBOX2_ASYNC_WRITE_POOL_BUSY);
    assert(Mbox2AsyncWriteRequestPoolComplete(
        &limitedPool, limitedSlots, first, firstId, 2, 0, fullBytes) ==
        MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolRelease(
        &limitedPool, limitedSlots, first, firstId) ==
        MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolMarkSubmitted(
        &limitedPool, limitedSlots, second, secondId) ==
        MBOX2_ASYNC_WRITE_POOL_OK);


    // Advancing a stream generation must not reuse buffers still owned by
    // outstanding USB requests. Their late completions retire them as stale.
    Mbox2AsyncWriteRequestPool generationPool;
    Mbox2AsyncWriteRequestSlot generationSlots[2];
    assert(Mbox2AsyncWriteRequestPoolInit(
        &generationPool, generationSlots, 2, 20));
    uint16_t oldIndex = 0, pendingIndex = 0;
    uint64_t oldRequest = 0, pendingRequest = 0;
    Mbox2AsyncWriteBatch generationBatch = batch;
    generationBatch.packets[0].bytes[0] = UINT8_C(0x5a);
    assert(Mbox2AsyncWriteRequestPoolAcquire(
        &generationPool, generationSlots, &oldIndex, &oldRequest) ==
        MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolPublish(
        &generationPool, generationSlots, oldIndex, oldRequest,
        &generationBatch) == MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolMarkSubmitted(
        &generationPool, generationSlots, oldIndex, oldRequest) ==
        MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolAcquire(
        &generationPool, generationSlots, &pendingIndex, &pendingRequest) ==
        MBOX2_ASYNC_WRITE_POOL_OK);
    assert(generationSlots[oldIndex].state ==
           MBOX2_ASYNC_WRITE_REQUEST_SUBMITTED);
    assert(Mbox2AsyncWriteRequestPoolAdvanceGeneration(
        &generationPool, generationSlots, 20) ==
        MBOX2_ASYNC_WRITE_POOL_INVALID);
    // A corrupt in-flight count must fail closed without changing generation
    // or clearing any request storage.
    --generationPool.inFlight;
    assert(Mbox2AsyncWriteRequestPoolAdvanceGeneration(
        &generationPool, generationSlots, 21) ==
        MBOX2_ASYNC_WRITE_POOL_INVALID);
    assert(generationPool.generation == 20);
    assert(generationSlots[oldIndex].state ==
           MBOX2_ASYNC_WRITE_REQUEST_SUBMITTED);
    assert(generationSlots[oldIndex].batch.packets[0].bytes[0] ==
           UINT8_C(0x5a));
    ++generationPool.inFlight;

    assert(Mbox2AsyncWriteRequestPoolAdvanceGeneration(
        &generationPool, generationSlots, 21) ==
        MBOX2_ASYNC_WRITE_POOL_OK);
    assert(generationPool.generation == 21);
    assert(generationPool.inFlight == 1);
    assert(generationSlots[oldIndex].state ==
           MBOX2_ASYNC_WRITE_REQUEST_SUBMITTED);
    assert(generationSlots[oldIndex].batch.packets[0].bytes[0] ==
           UINT8_C(0x5a));
    assert(generationSlots[pendingIndex].state ==
           MBOX2_ASYNC_WRITE_REQUEST_FREE);

    uint16_t newIndex = 0;
    uint64_t newRequest = 0;
    assert(Mbox2AsyncWriteRequestPoolAcquire(
        &generationPool, generationSlots, &newIndex, &newRequest) ==
        MBOX2_ASYNC_WRITE_POOL_OK);
    assert(newIndex == pendingIndex);
    assert(newRequest > oldRequest);
    assert(Mbox2AsyncWriteRequestPoolPublish(
        &generationPool, generationSlots, newIndex, newRequest, &batch) ==
        MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolMarkSubmitted(
        &generationPool, generationSlots, newIndex, newRequest) ==
        MBOX2_ASYNC_WRITE_POOL_OK);
    assert(generationPool.inFlight == 2);

    // The old callback releases only its own old-generation slot.
    assert(Mbox2AsyncWriteRequestPoolComplete(
        &generationPool, generationSlots, oldIndex, oldRequest,
        20, 0, fullBytes) == MBOX2_ASYNC_WRITE_POOL_STALE);
    assert(generationPool.inFlight == 1);
    assert(generationSlots[oldIndex].state == MBOX2_ASYNC_WRITE_REQUEST_FREE);
    assert(generationSlots[newIndex].state ==
           MBOX2_ASYNC_WRITE_REQUEST_SUBMITTED);

    // A duplicate old callback cannot affect a subsequently reused slot.
    uint16_t reusedIndex = 0;
    uint64_t reusedRequest = 0;
    assert(Mbox2AsyncWriteRequestPoolAcquire(
        &generationPool, generationSlots, &reusedIndex, &reusedRequest) ==
        MBOX2_ASYNC_WRITE_POOL_OK);
    assert(reusedIndex == oldIndex && reusedRequest > newRequest);
    assert(Mbox2AsyncWriteRequestPoolComplete(
        &generationPool, generationSlots, oldIndex, oldRequest,
        20, 0, fullBytes) == MBOX2_ASYNC_WRITE_POOL_STALE);
    assert(generationSlots[oldIndex].requestId == reusedRequest);
    assert(generationSlots[oldIndex].state ==
           MBOX2_ASYNC_WRITE_REQUEST_COMPOSING);
    assert(generationPool.inFlight == 1);

    assert(Mbox2AsyncWriteRequestPoolComplete(
        &generationPool, generationSlots, newIndex, newRequest,
        21, 0, fullBytes) == MBOX2_ASYNC_WRITE_POOL_OK);
    assert(generationPool.inFlight == 0);
    assert(Mbox2AsyncWriteRequestPoolRelease(
        &generationPool, generationSlots, newIndex, newRequest) ==
        MBOX2_ASYNC_WRITE_POOL_OK);
    assert(Mbox2AsyncWriteRequestPoolCancel(
        &generationPool, generationSlots, reusedIndex, reusedRequest) ==
        MBOX2_ASYNC_WRITE_POOL_OK);

    return 0;
}
