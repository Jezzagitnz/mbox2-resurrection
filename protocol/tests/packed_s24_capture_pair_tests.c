#include "mbox2/packed_s24_capture_pair.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

static Mbox2PackedS24StereoFrame make_frame(uint8_t seed) {
    Mbox2PackedS24StereoFrame frame = {{
        seed, (uint8_t)(seed + 1), (uint8_t)(seed + 2),
        (uint8_t)(seed + 3), (uint8_t)(seed + 4), (uint8_t)(seed + 5)
    }};
    return frame;
}

int main(void) {
    Mbox2PackedCaptureRingState state4;
    Mbox2PackedCaptureRingState state5;
    Mbox2PackedS24StereoFrame slots4[8] = {{{0}}};
    Mbox2PackedS24StereoFrame slots5[8] = {{{0}}};
    Mbox2PackedS24QuadFrame output[8] = {{{0}}};

    assert(Mbox2PackedCaptureRingInit(&state4, 8, 7));
    assert(Mbox2PackedCaptureRingInit(&state5, 8, 7));

    for (uint8_t i = 0; i < 5; ++i) {
        Mbox2PackedS24StereoFrame a = make_frame((uint8_t)(10 + i * 8));
        assert(Mbox2PackedCaptureRingPush(&state4, slots4, &a, 7) ==
               MBOX2_PACKED_CAPTURE_OK);
    }
    for (uint8_t i = 0; i < 3; ++i) {
        Mbox2PackedS24StereoFrame b = make_frame((uint8_t)(100 + i * 8));
        assert(Mbox2PackedCaptureRingPush(&state5, slots5, &b, 7) ==
               MBOX2_PACKED_CAPTURE_OK);
    }

    uint64_t ready = 0;
    assert(Mbox2PackedCapturePairReadyFrames(
               &state4, &state5, 7, &ready) == MBOX2_PACKED_CAPTURE_OK);
    assert(ready == 3);

    assert(Mbox2PackedCapturePairRead(
               &state4, slots4, &state5, slots5, output, 4, 7) ==
           MBOX2_PACKED_CAPTURE_NOT_READY);
    assert(state4.read_frame == 0 && state5.read_frame == 0);

    assert(Mbox2PackedCapturePairRead(
               &state4, slots4, &state5, slots5, output, 3, 7) ==
           MBOX2_PACKED_CAPTURE_OK);
    assert(state4.read_frame == 3 && state5.read_frame == 3);
    assert(output[0].bytes[0] == 10);
    assert(output[0].bytes[6] == 100);
    assert(output[2].bytes[0] == 26);
    assert(output[2].bytes[6] == 116);

    // Interface 5 catches up; the ready watermark is always the lower pair.
    for (uint8_t i = 3; i < 6; ++i) {
        Mbox2PackedS24StereoFrame b = make_frame((uint8_t)(100 + i * 8));
        assert(Mbox2PackedCaptureRingPush(&state5, slots5, &b, 7) ==
               MBOX2_PACKED_CAPTURE_OK);
    }
    assert(Mbox2PackedCapturePairReadyFrames(
               &state4, &state5, 7, &ready) == MBOX2_PACKED_CAPTURE_OK);
    assert(ready == 2);

    // Read counters must remain paired; a mismatch is a hard invariant error.
    __atomic_store_n(&state5.read_frame, 2, __ATOMIC_RELEASE);
    assert(Mbox2PackedCapturePairReadyFrames(
               &state4, &state5, 7, &ready) == MBOX2_PACKED_CAPTURE_INVALID);
    __atomic_store_n(&state5.read_frame, 3, __ATOMIC_RELEASE);

    // Full is a discontinuity: report it rather than compressing sample time.
    for (uint8_t i = 5; i < 11; ++i) {
        Mbox2PackedS24StereoFrame a = make_frame((uint8_t)(10 + i * 8));
        assert(Mbox2PackedCaptureRingPush(&state4, slots4, &a, 7) ==
               MBOX2_PACKED_CAPTURE_OK);
    }
    Mbox2PackedS24StereoFrame full = make_frame(250);
    assert(Mbox2PackedCaptureRingPush(&state4, slots4, &full, 7) ==
           MBOX2_PACKED_CAPTURE_FULL);
    assert(state4.overrun_events == 1);
    assert(state4.write_frame == 11);

    assert(Mbox2PackedCapturePairReadyFrames(
               &state4, &state5, 8, &ready) ==
           MBOX2_PACKED_CAPTURE_STALE_GENERATION);

    return 0;
}
