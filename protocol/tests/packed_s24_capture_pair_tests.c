#include "mbox2/packed_s24_capture_pair.h"

#include <assert.h>
#include <stdint.h>

static Mbox2PackedS24StereoFrame make_frame(uint8_t seed) {
    Mbox2PackedS24StereoFrame frame = {{
        seed, (uint8_t)(seed + 1), (uint8_t)(seed + 2),
        (uint8_t)(seed + 3), (uint8_t)(seed + 4), (uint8_t)(seed + 5)
    }};
    return frame;
}

int main(void) {
    Mbox2PackedCapturePairState pair;
    Mbox2PackedCaptureRingState interface4;
    Mbox2PackedCaptureRingState interface5;
    Mbox2PackedS24StereoFrame slots4[8] = {0};
    Mbox2PackedS24StereoFrame slots5[8] = {0};
    Mbox2PackedS24QuadFrame output[8] = {0};

    assert(!Mbox2PackedCapturePairInit(
        &pair, &interface4, &interface5, 7, 7));
    assert(Mbox2PackedCapturePairInit(
        &pair, &interface4, &interface5, 8, 7));

    for (uint8_t i = 0; i < 5; ++i) {
        Mbox2PackedS24StereoFrame a = make_frame((uint8_t)(10 + i * 8));
        assert(Mbox2PackedCaptureRingPush(
                   &pair, &interface4, slots4, &a, 7) ==
               MBOX2_PACKED_CAPTURE_OK);
    }
    for (uint8_t i = 0; i < 3; ++i) {
        Mbox2PackedS24StereoFrame b = make_frame((uint8_t)(100 + i * 8));
        assert(Mbox2PackedCaptureRingPush(
                   &pair, &interface5, slots5, &b, 7) ==
               MBOX2_PACKED_CAPTURE_OK);
    }

    uint64_t ready = 0;
    assert(Mbox2PackedCapturePairReadyFrames(
               &pair, &interface4, &interface5, 7, &ready) ==
           MBOX2_PACKED_CAPTURE_OK);
    assert(ready == 3);

    assert(Mbox2PackedCapturePairRead(
               &pair, &interface4, slots4, &interface5, slots5,
               output, 4, 7) == MBOX2_PACKED_CAPTURE_NOT_READY);
    assert(pair.read_frame == 0);

    assert(Mbox2PackedCapturePairRead(
               &pair, &interface4, slots4, &interface5, slots5,
               output, 3, 7) == MBOX2_PACKED_CAPTURE_OK);
    assert(pair.read_frame == 3);
    assert(output[0].bytes[0] == 10);
    assert(output[0].bytes[6] == 100);
    assert(output[2].bytes[0] == 26);
    assert(output[2].bytes[6] == 116);

    // Interface 5 catches up; the ready watermark remains the slower pair.
    for (uint8_t i = 3; i < 6; ++i) {
        Mbox2PackedS24StereoFrame b = make_frame((uint8_t)(100 + i * 8));
        assert(Mbox2PackedCaptureRingPush(
                   &pair, &interface5, slots5, &b, 7) ==
               MBOX2_PACKED_CAPTURE_OK);
    }
    assert(Mbox2PackedCapturePairReadyFrames(
               &pair, &interface4, &interface5, 7, &ready) ==
           MBOX2_PACKED_CAPTURE_OK);
    assert(ready == 2);

    assert(Mbox2PackedCapturePairRead(
               &pair, &interface4, slots4, &interface5, slots5,
               output, 2, 7) == MBOX2_PACKED_CAPTURE_OK);
    assert(pair.read_frame == 5);

    // The pair reader also preserves alignment across the circular wrap.
    for (uint8_t i = 5; i < 13; ++i) {
        Mbox2PackedS24StereoFrame a = make_frame((uint8_t)(10 + i * 8));
        assert(Mbox2PackedCaptureRingPush(
                   &pair, &interface4, slots4, &a, 7) ==
               MBOX2_PACKED_CAPTURE_OK);
    }
    assert(Mbox2PackedCapturePairReadyFrames(
               &pair, &interface4, &interface5, 7, &ready) ==
           MBOX2_PACKED_CAPTURE_OK);
    assert(ready == 1);
    assert(Mbox2PackedCapturePairRead(
               &pair, &interface4, slots4, &interface5, slots5,
               output, 1, 7) == MBOX2_PACKED_CAPTURE_OK);
    assert(pair.read_frame == 6);
    assert(output[0].bytes[0] == 50);
    assert(output[0].bytes[6] == 140);

    Mbox2PackedS24StereoFrame final_frame = make_frame(220);
    assert(Mbox2PackedCaptureRingPush(
               &pair, &interface4, slots4, &final_frame, 7) ==
           MBOX2_PACKED_CAPTURE_OK);
    Mbox2PackedS24StereoFrame full = make_frame(250);
    assert(Mbox2PackedCaptureRingPush(
               &pair, &interface4, slots4, &full, 7) ==
           MBOX2_PACKED_CAPTURE_FULL);
    assert(interface4.overrun_events == 1);
    assert(interface4.write_frame == 14);
    assert(pair.read_frame == 6);

    assert(Mbox2PackedCapturePairReadyFrames(
               &pair, &interface4, &interface5, 8, &ready) ==
           MBOX2_PACKED_CAPTURE_STALE_GENERATION);

    return 0;
}
