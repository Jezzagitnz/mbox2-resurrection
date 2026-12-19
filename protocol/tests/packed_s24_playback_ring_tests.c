#include "mbox2/packed_s24_playback_ring.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

static Mbox2PackedPlaybackFrame make_frame(uint64_t sample_time,
                                           uint8_t seed) {
    Mbox2PackedPlaybackFrame frame = {
        .sample_time = sample_time,
        .samples = {{
            seed, (uint8_t)(seed + 1), (uint8_t)(seed + 2),
            (uint8_t)(seed + 3), (uint8_t)(seed + 4), (uint8_t)(seed + 5)
        }}
    };
    return frame;
}

int main(void) {
    Mbox2PackedPlaybackRingState state;
    Mbox2PackedPlaybackSlot slots[8] = {0};
    Mbox2PackedPlaybackFrame frame = {0};

    assert(Mbox2PackedPlaybackRingAtomicsAreLockFree());
    assert(!Mbox2PackedPlaybackRingInit(&state, slots, 7, 3));
    assert(Mbox2PackedPlaybackRingInit(&state, slots, 8, 3));

    for (uint64_t i = 0; i < 8; ++i) {
        Mbox2PackedPlaybackFrame input = make_frame(i, (uint8_t)(20 + i * 8));
        assert(Mbox2PackedPlaybackRingWrite(&state, slots, &input, 3) ==
               MBOX2_PACKED_PLAYBACK_RING_OK);
    }

    assert(Mbox2PackedPlaybackRingRead(&state, slots, 3, 3, &frame) ==
           MBOX2_PACKED_PLAYBACK_RING_OK);
    assert(frame.sample_time == 3);
    assert(frame.samples.bytes[0] == 44);
    assert(frame.samples.bytes[5] == 49);

    assert(Mbox2PackedPlaybackRingRead(&state, slots, 9, 3, &frame) ==
           MBOX2_PACKED_PLAYBACK_RING_MISSING);

    // A newer sample may reuse a wrapped slot; the old absolute time goes stale.
    Mbox2PackedPlaybackFrame wrapped = make_frame(8, 180);
    assert(Mbox2PackedPlaybackRingWrite(&state, slots, &wrapped, 3) ==
           MBOX2_PACKED_PLAYBACK_RING_OK);
    assert(Mbox2PackedPlaybackRingRead(&state, slots, 0, 3, &frame) ==
           MBOX2_PACKED_PLAYBACK_RING_MISSING);
    assert(Mbox2PackedPlaybackRingRead(&state, slots, 8, 3, &frame) ==
           MBOX2_PACKED_PLAYBACK_RING_OK);
    assert(frame.samples.bytes[0] == 180);

    Mbox2PackedPlaybackFrame delayed = make_frame(0, 1);
    assert(Mbox2PackedPlaybackRingWrite(&state, slots, &delayed, 3) ==
           MBOX2_PACKED_PLAYBACK_RING_STALE_SAMPLE);
    assert(state.stale_sample_events == 1);

    // One four-frame USB packet reads three valid frames and zero-fills one.
    Mbox2PackedPlaybackFrame batch[4] = {0};
    uint32_t missing = 0;
    assert(Mbox2PackedPlaybackRingReadBatch(
               &state, slots, 6, 4, 3, batch, &missing) ==
           MBOX2_PACKED_PLAYBACK_RING_OK);
    assert(missing == 1);
    assert(batch[0].sample_time == 6 && batch[0].samples.bytes[0] == 68);
    assert(batch[1].sample_time == 7 && batch[1].samples.bytes[0] == 76);
    assert(batch[2].sample_time == 8 && batch[2].samples.bytes[0] == 180);
    assert(batch[3].sample_time == 9);
    for (unsigned int i = 0; i < MBOX2_PACKED_S24_STEREO_FRAME_BYTES; ++i) {
        assert(batch[3].samples.bytes[i] == 0);
    }

    assert(Mbox2PackedPlaybackRingRead(&state, slots, 8, 4, &frame) ==
           MBOX2_PACKED_PLAYBACK_RING_STALE_GENERATION);
    assert(state.stale_generation_events == 1);

    // An interrupted writer (odd sequence) is treated as a missing sample.
    __atomic_store_n(&slots[1].sequence, UINT64_C(3), __ATOMIC_SEQ_CST);
    assert(Mbox2PackedPlaybackRingRead(&state, slots, 9, 3, &frame) ==
           MBOX2_PACKED_PLAYBACK_RING_MISSING);

    return 0;
}
