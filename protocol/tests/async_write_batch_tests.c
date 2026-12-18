#include "mbox2/async_write_batch.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

static Mbox2PackedPlaybackFrame make_frame(uint64_t sampleTime,
                                           uint8_t seed) {
    Mbox2PackedPlaybackFrame frame = {
        .sample_time = sampleTime,
        .samples = {{
            seed, (uint8_t)(seed + 1), (uint8_t)(seed + 2),
            (uint8_t)(seed + 3), (uint8_t)(seed + 4), (uint8_t)(seed + 5)
        }}
    };
    return frame;
}

static void fill_ring(Mbox2PackedPlaybackRingState *state,
                      Mbox2PackedPlaybackSlot *slots,
                      uint32_t capacity,
                      uint64_t generation,
                      uint64_t first,
                      uint64_t end) {
    assert(Mbox2PackedPlaybackRingInit(
        state, slots, capacity, generation));
    for (uint64_t sampleTime = first; sampleTime < end; ++sampleTime) {
        Mbox2PackedPlaybackFrame frame =
            make_frame(sampleTime, (uint8_t)(sampleTime & 0xFF));
        assert(Mbox2PackedPlaybackRingWrite(
            state, slots, &frame, generation) ==
            MBOX2_PACKED_PLAYBACK_RING_OK);
    }
}

int main(void) {
    Mbox2PackedPlaybackRingState ring;
    Mbox2PackedPlaybackSlot slots[256] = {0};
    fill_ring(&ring, slots, 256, 11, 0, 192);

    const uint8_t feedback48[3] = {0x00, 0x00, 0x0C};
    const uint32_t q16_48 = Mbox2Feedback10_14ToQ16(feedback48);
    uint32_t accumulator = 0;
    uint64_t nextSampleTime = 0;
    Mbox2AsyncWriteBatch batch = {0};

    assert(Mbox2AsyncWriteComposeBatch(
        q16_48, &accumulator, &ring, slots, &nextSampleTime, 11, &batch) ==
        MBOX2_ASYNC_WRITE_COMPOSE_OK);
    assert(batch.firstSampleTime == 0);
    assert(batch.nextSampleTime == 192);
    assert(nextSampleTime == 192);
    assert(accumulator == 0);
    assert(batch.missingSampleFrames == 0);
    for (unsigned int i = 0; i < MBOX2_ASYNC_WRITE_FRAMES_PER_LIST; ++i) {
        assert(batch.packets[i].sampleFrames == 48);
        assert(batch.packets[i].requestBytes == 288);
        assert(batch.packets[i].bytes[0] == (uint8_t)(i * 48));
    }

    // Missing playback samples are zero-filled without changing packet cadence.
    fill_ring(&ring, slots, 256, 12, 0, 48);
    for (uint64_t sampleTime = 96; sampleTime < 192; ++sampleTime) {
        Mbox2PackedPlaybackFrame frame =
            make_frame(sampleTime, (uint8_t)(sampleTime & 0xFF));
        assert(Mbox2PackedPlaybackRingWrite(
            &ring, slots, &frame, 12) == MBOX2_PACKED_PLAYBACK_RING_OK);
    }
    accumulator = 0;
    nextSampleTime = 0;
    assert(Mbox2AsyncWriteComposeBatch(
        q16_48, &accumulator, &ring, slots, &nextSampleTime, 12, &batch) ==
        MBOX2_ASYNC_WRITE_COMPOSE_OK);
    assert(batch.missingSampleFrames == 48);
    assert(batch.packets[1].requestBytes == 288);
    for (unsigned int i = 0; i < batch.packets[1].requestBytes; ++i) {
        assert(batch.packets[1].bytes[i] == 0);
    }
    assert(batch.packets[2].bytes[0] == 96);

    // Fractional 44.1 kHz feedback produces 44-frame, 264-byte packets here.
    fill_ring(&ring, slots, 256, 13, 0, 192);
    const uint8_t feedback441[3] = {0x67, 0x06, 0x0B};
    const uint32_t q16_441 = Mbox2Feedback10_14ToQ16(feedback441);
    accumulator = 0;
    nextSampleTime = 0;
    assert(Mbox2AsyncWriteComposeBatch(
        q16_441, &accumulator, &ring, slots, &nextSampleTime, 13, &batch) ==
        MBOX2_ASYNC_WRITE_COMPOSE_OK);
    assert(batch.nextSampleTime == 176);
    assert(nextSampleTime == 176);
    assert(accumulator == (UINT32_C(0x199C) * 4));
    for (unsigned int i = 0; i < MBOX2_ASYNC_WRITE_FRAMES_PER_LIST; ++i) {
        assert(batch.packets[i].sampleFrames == 44);
        assert(batch.packets[i].requestBytes == 264);
    }

    // A slightly fast 48 kHz clock uses 49-frame packets where needed.
    fill_ring(&ring, slots, 256, 14, 0, 200);
    const uint32_t q16_48k_plus_half =
        (UINT32_C(48) << 16) + (UINT32_C(1) << 15);
    accumulator = 0;
    nextSampleTime = 0;
    assert(Mbox2AsyncWriteComposeBatch(
        q16_48k_plus_half, &accumulator, &ring, slots,
        &nextSampleTime, 14, &batch) == MBOX2_ASYNC_WRITE_COMPOSE_OK);
    assert(batch.nextSampleTime == 194);
    assert(batch.packets[0].sampleFrames == 48);
    assert(batch.packets[1].sampleFrames == 49);
    assert(batch.packets[1].requestBytes == 294);
    assert(batch.packets[2].sampleFrames == 48);
    assert(batch.packets[3].sampleFrames == 49);
    assert(batch.packets[3].requestBytes == 294);

    // A stale generation or invalid feedback cannot partially advance time.
    accumulator = 7;
    nextSampleTime = 123;
    const Mbox2AsyncWriteBatch previousBatch = batch;
    assert(Mbox2AsyncWriteComposeBatch(
        q16_48, &accumulator, &ring, slots, &nextSampleTime, 99, &batch) ==
        MBOX2_ASYNC_WRITE_COMPOSE_RING_GENERATION);
    assert(accumulator == 7 && nextSampleTime == 123);
    assert(memcmp(&batch, &previousBatch, sizeof(batch)) == 0);

    assert(Mbox2AsyncWriteComposeBatch(
        0, &accumulator, &ring, slots, &nextSampleTime, 13, &batch) ==
        MBOX2_ASYNC_WRITE_COMPOSE_INVALID_FEEDBACK);
    assert(accumulator == 7 && nextSampleTime == 123);

    nextSampleTime = UINT64_MAX - 20;
    assert(Mbox2AsyncWriteComposeBatch(
        q16_48, &accumulator, &ring, slots, &nextSampleTime, 13, &batch) ==
        MBOX2_ASYNC_WRITE_COMPOSE_SAMPLE_TIME_OVERFLOW);
    assert(accumulator == 7 && nextSampleTime == UINT64_MAX - 20);

    // Original no-feedback fallback: 44.1 kHz distributes its extra frame
    // every tenth USB frame using the thousandths accumulator.
    Mbox2AsyncWriteExternalRateState externalState = {0};
    uint16_t externalFrames = 0;
    uint16_t externalBytes = 0;
    for (unsigned int i = 0; i < 9; ++i) {
        assert(Mbox2AsyncWriteExternalRateNextSampleFrames(
            (Mbox2FeedbackRate){44100, 0}, &externalState, 6, 294,
            &externalFrames, &externalBytes));
        assert(externalFrames == 44 && externalBytes == 264);
    }
    assert(externalState.thousandthsAccumulator == 900);
    assert(Mbox2AsyncWriteExternalRateNextSampleFrames(
        (Mbox2FeedbackRate){44100, 0}, &externalState, 6, 294,
        &externalFrames, &externalBytes));
    assert(externalFrames == 45 && externalBytes == 270);
    assert(externalState.thousandthsAccumulator == 0);

    // A carried Q16 fraction is converted to thousandths once, then cleared.
    externalState = (Mbox2AsyncWriteExternalRateState){65535, 999};
    assert(Mbox2AsyncWriteExternalRateNextSampleFrames(
        (Mbox2FeedbackRate){48000, 0}, &externalState, 6, 294,
        &externalFrames, &externalBytes));
    assert(externalFrames == 49 && externalBytes == 294);
    assert(externalState.q16Carry == 0);
    assert(externalState.thousandthsAccumulator == 998);

    // Compose the fallback mode into the same four-frame packed-S24 batch.
    fill_ring(&ring, slots, 256, 15, 0, 200);
    externalState = (Mbox2AsyncWriteExternalRateState){0};
    nextSampleTime = 0;
    assert(Mbox2AsyncWriteComposeBatchFromExternalRate(
        (Mbox2FeedbackRate){48000, 0}, &externalState,
        &ring, slots, &nextSampleTime, 15, &batch) ==
        MBOX2_ASYNC_WRITE_COMPOSE_OK);
    assert(batch.firstSampleTime == 0 && batch.nextSampleTime == 192);
    assert(nextSampleTime == 192 && externalState.thousandthsAccumulator == 0);
    for (unsigned int i = 0; i < MBOX2_ASYNC_WRITE_FRAMES_PER_LIST; ++i) {
        assert(batch.packets[i].sampleFrames == 48);
        assert(batch.packets[i].requestBytes == 288);
    }

    // A rejected fallback rate cannot partially advance state, time or output.
    externalState = (Mbox2AsyncWriteExternalRateState){123, 456};
    nextSampleTime = 17;
    const Mbox2AsyncWriteBatch fallbackPreviousBatch = batch;
    assert(Mbox2AsyncWriteComposeBatchFromExternalRate(
        (Mbox2FeedbackRate){50000, 0}, &externalState,
        &ring, slots, &nextSampleTime, 15, &batch) ==
        MBOX2_ASYNC_WRITE_COMPOSE_INVALID_EXTERNAL_RATE);
    assert(externalState.q16Carry == 123);
    assert(externalState.thousandthsAccumulator == 456);
    assert(nextSampleTime == 17);
    assert(memcmp(&batch, &fallbackPreviousBatch, sizeof(batch)) == 0);

    return 0;
}
