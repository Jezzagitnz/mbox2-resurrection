#include "mbox2/feedback_10_14.h"

#include <assert.h>
#include <stdint.h>

int main(void) {
    const uint8_t feedback_48k[3] = {0x00, 0x00, 0x0C};
    const uint32_t q16_48k = Mbox2Feedback10_14ToQ16(feedback_48k);
    assert(q16_48k == UINT32_C(0x00300000));
    assert(Mbox2FeedbackQ16IsPlausibleRate(q16_48k));

    uint32_t accumulator = 0;
    uint16_t sample_frames = 0;
    for (unsigned int i = 0; i < 10; ++i) {
        assert(Mbox2FeedbackNextSampleFrames(
            q16_48k, &accumulator, &sample_frames));
        assert(sample_frames == 48);
        assert(accumulator == 0);
    }

    // A rounded 44.1-sample-frame-per-USB-frame value. The Q16 accumulator
    // distributes the fractional sample instead of forcing 44 every frame.
    const uint8_t feedback_44k1[3] = {0x67, 0x06, 0x0B};
    const uint32_t q16_44k1 = Mbox2Feedback10_14ToQ16(feedback_44k1);
    assert(q16_44k1 == UINT32_C(0x002C199C));
    assert(Mbox2FeedbackQ16IsPlausibleRate(q16_44k1));

    accumulator = 0;
    unsigned int total_frames = 0;
    unsigned int extra_frame_count = 0;
    for (unsigned int i = 0; i < 10; ++i) {
        assert(Mbox2FeedbackNextSampleFrames(
            q16_44k1, &accumulator, &sample_frames));
        assert(sample_frames == 44 || sample_frames == 45);
        total_frames += sample_frames;
        if (sample_frames == 45) {
            ++extra_frame_count;
        }
    }
    assert(total_frames == 441);
    assert(extra_frame_count == 1);

    accumulator = 123;
    sample_frames = 456;
    assert(!Mbox2FeedbackNextSampleFrames(
        0, &accumulator, &sample_frames));
    assert(accumulator == 123);
    assert(sample_frames == 456);
    assert(!Mbox2FeedbackNextSampleFrames(q16_48k, 0, &sample_frames));
    assert(!Mbox2FeedbackNextSampleFrames(q16_48k, &accumulator, 0));
    assert(Mbox2Feedback10_14ToQ16(0) == 0);
    accumulator = MBOX2_FEEDBACK_Q16_ONE;
    assert(!Mbox2FeedbackNextSampleFrames(
        q16_48k, &accumulator, &sample_frames));
    assert(accumulator == MBOX2_FEEDBACK_Q16_ONE);

    Mbox2AsyncWriteFramePlan plan[MBOX2_ASYNC_WRITE_FRAMES_PER_LIST] = {{0, 0}};
    accumulator = 0;
    assert(Mbox2AsyncWriteBuildFrameList(
        q16_48k, &accumulator, 6, 294, plan));
    for (unsigned int i = 0; i < MBOX2_ASYNC_WRITE_FRAMES_PER_LIST; ++i) {
        assert(plan[i].sampleFrames == 48);
        assert(plan[i].requestBytes == 288);
    }
    assert(accumulator == 0);

    // A slightly fast 48 kHz clock can legitimately require 49 samples in
    // some 1 ms frames; 49 stereo S24 frames occupy 294 of the 296 bytes.
    const uint32_t q16_48k_plus_half =
        (UINT32_C(48) << 16) + (UINT32_C(1) << 15);
    assert(Mbox2FeedbackQ16IsPlausibleRate(q16_48k_plus_half));
    accumulator = 0;
    assert(Mbox2AsyncWriteBuildFrameList(
        q16_48k_plus_half, &accumulator, 6, 294, plan));
    assert(plan[0].sampleFrames == 48 && plan[0].requestBytes == 288);
    assert(plan[1].sampleFrames == 49 && plan[1].requestBytes == 294);
    assert(plan[2].sampleFrames == 48 && plan[2].requestBytes == 288);
    assert(plan[3].sampleFrames == 49 && plan[3].requestBytes == 294);
    assert(!Mbox2FeedbackQ16IsPlausibleRate(q16_48k_plus_half + 1));
    assert(!Mbox2FeedbackQ16IsPlausibleRate(
        MBOX2_FEEDBACK_Q16_MIN - 1));

    accumulator = 0;
    total_frames = 0;
    extra_frame_count = 0;
    for (unsigned int list = 0; list < 3; ++list) {
        assert(Mbox2AsyncWriteBuildFrameList(
            q16_44k1, &accumulator, 6, 294, plan));
        for (unsigned int i = 0; i < MBOX2_ASYNC_WRITE_FRAMES_PER_LIST; ++i) {
            assert(plan[i].requestBytes == plan[i].sampleFrames * 6);
            assert(plan[i].requestBytes <= 296);
            total_frames += plan[i].sampleFrames;
            if (plan[i].sampleFrames == 45) {
                ++extra_frame_count;
            }
        }
    }
    assert(total_frames == 529);
    assert(extra_frame_count == 1);

    accumulator = 77;
    plan[0].sampleFrames = 123;
    plan[0].requestBytes = 456;
    assert(!Mbox2AsyncWriteBuildFrameList(
        q16_48k, &accumulator, 6, 287, plan));
    assert(accumulator == 77);
    assert(plan[0].sampleFrames == 123);
    assert(plan[0].requestBytes == 456);

    return 0;
}
