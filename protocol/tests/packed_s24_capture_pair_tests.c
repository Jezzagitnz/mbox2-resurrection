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

    // AdaptiveRead packet ingestion preserves the expected frame count when
    // the USB completion is short, zero-filling missing packed-S24 bytes.
    Mbox2PackedCapturePairState packetPair;
    Mbox2PackedCaptureRingState packetInterface4;
    Mbox2PackedCaptureRingState packetInterface5;
    Mbox2PackedS24StereoFrame packetSlots4[64] = {0};
    Mbox2PackedS24StereoFrame packetSlots5[64] = {0};
    Mbox2PackedS24QuadFrame packetOutput[64] = {0};
    uint8_t fullPacket[48 * MBOX2_PACKED_S24_STEREO_FRAME_BYTES];
    uint8_t shortPacket[45 * MBOX2_PACKED_S24_STEREO_FRAME_BYTES];
    for (unsigned int i = 0; i < sizeof(fullPacket); ++i) {
        fullPacket[i] = (uint8_t)i;
    }
    for (unsigned int i = 0; i < sizeof(shortPacket); ++i) {
        shortPacket[i] = (uint8_t)(200 + i);
    }
    assert(Mbox2PackedCapturePairInit(
        &packetPair, &packetInterface4, &packetInterface5, 64, 9));
    assert(Mbox2PackedCaptureRingPushIsochPacket(
        &packetPair, &packetInterface4, packetSlots4,
        fullPacket, sizeof(fullPacket), 48, 9) == MBOX2_PACKED_CAPTURE_OK);
    assert(Mbox2PackedCaptureRingPushIsochPacket(
        &packetPair, &packetInterface5, packetSlots5,
        shortPacket, sizeof(shortPacket), 48, 9) ==
        MBOX2_PACKED_CAPTURE_UNDERRUN);
    assert(packetInterface4.write_frame == 48);
    assert(packetInterface5.write_frame == 48);
    assert(packetInterface4.underrun_events == 0);
    assert(packetInterface5.underrun_events == 1);
    assert(Mbox2PackedCapturePairRead(
        &packetPair, &packetInterface4, packetSlots4,
        &packetInterface5, packetSlots5, packetOutput, 48, 9) ==
        MBOX2_PACKED_CAPTURE_OK);
    assert(packetOutput[0].bytes[0] == fullPacket[0]);
    assert(packetOutput[0].bytes[6] == shortPacket[0]);
    for (unsigned int i = 0; i < MBOX2_PACKED_S24_STEREO_FRAME_BYTES; ++i) {
        assert(packetOutput[45].bytes[6 + i] == 0);
        assert(packetOutput[46].bytes[6 + i] == 0);
        assert(packetOutput[47].bytes[6 + i] == 0);
    }
    assert(packetPair.read_frame == 48);

    // A packet larger than the expected isochronous request is rejected
    // without advancing that interface's producer cursor.
    assert(Mbox2PackedCapturePairInit(
        &packetPair, &packetInterface4, &packetInterface5, 64, 10));
    assert(Mbox2PackedCaptureRingPushIsochPacket(
        &packetPair, &packetInterface4, packetSlots4,
        fullPacket, sizeof(fullPacket), 47, 10) ==
        MBOX2_PACKED_CAPTURE_INVALID);
    assert(packetInterface4.write_frame == 0);

    return 0;
}
