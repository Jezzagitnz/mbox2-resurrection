#include "mbox2/pcm_ring_bridge.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

static Mbox2PackedS24StereoFrame stereo(uint8_t a0, uint8_t a1, uint8_t a2,
                                        uint8_t b0, uint8_t b1, uint8_t b2) {
    Mbox2PackedS24StereoFrame frame = {{a0, a1, a2, b0, b1, b2}};
    return frame;
}

int main(void) {
    Mbox2TransportRegion region = {0};
    region.active_capture_channels = 4;
    region.active_playback_channels = 2;
    region.capture_capacity_frames = 8;
    region.playback_capacity_frames = 8;
    Mbox2AtomicStoreRelease(&region.generation, 1);

    Mbox2PackedCapturePairState pair;
    Mbox2PackedCaptureRingState capture4 = {0};
    Mbox2PackedCaptureRingState capture5 = {0};
    Mbox2PackedS24StereoFrame slots4[8] = {0};
    Mbox2PackedS24StereoFrame slots5[8] = {0};
    Mbox2CaptureFrame shared_capture_slots[8] = {0};

    assert(Mbox2PackedCapturePairInit(
        &pair, &capture4, &capture5, 8, 1));
    assert(Mbox2PackedCaptureRingPush(
        &pair, &capture4, slots4,
        &(Mbox2PackedS24StereoFrame){{0x80, 0, 0, 0x40, 0, 0}},
        1) == MBOX2_PACKED_CAPTURE_OK);
    assert(Mbox2PackedCaptureRingPush(
        &pair, &capture5, slots5,
        &(Mbox2PackedS24StereoFrame){{0x7F, 0xFF, 0xFF, 0xC0, 0, 0}},
        1) == MBOX2_PACKED_CAPTURE_OK);

    assert(Mbox2PackedCapturePairDrainToTransport(
        &pair, &capture4, slots4, &capture5, slots5,
        &region, shared_capture_slots, 1, 1) == MBOX2_PCM_BRIDGE_OK);
    assert(pair.read_frame == 1);
    assert(region.capture_write_frame == 1);

    Mbox2CaptureFrame captured = {0};
    assert(Mbox2CaptureRingPop(
        &region, shared_capture_slots, &captured, 1) ==
        MBOX2_CAPTURE_RING_OK);
    assert(captured.samples[0] == -1.0f);
    assert(captured.samples[1] == 0.5f);
    assert(captured.samples[2] == (8388607.0f / 8388608.0f));
    assert(captured.samples[3] == -0.5f);

    // Preflight must not consume the paired source frames if the HAL FIFO is full.
    Mbox2PackedCapturePairState full_pair;
    Mbox2PackedCaptureRingState full4 = {0};
    Mbox2PackedCaptureRingState full5 = {0};
    Mbox2PackedS24StereoFrame full_slots4[8] = {0};
    Mbox2PackedS24StereoFrame full_slots5[8] = {0};
    Mbox2CaptureFrame full_shared_slots[8] = {0};
    assert(Mbox2PackedCapturePairInit(
        &full_pair, &full4, &full5, 8, 1));
    assert(Mbox2PackedCaptureRingPush(
        &full_pair, &full4, full_slots4,
        &(Mbox2PackedS24StereoFrame){{0, 0, 1, 0, 0, 2}},
        1) == MBOX2_PACKED_CAPTURE_OK);
    assert(Mbox2PackedCaptureRingPush(
        &full_pair, &full5, full_slots5,
        &(Mbox2PackedS24StereoFrame){{0, 0, 3, 0, 0, 4}},
        1) == MBOX2_PACKED_CAPTURE_OK);
    Mbox2CaptureFrame silence = {0};
    for (uint32_t i = 0; i < 8; ++i) {
        assert(Mbox2CaptureRingPush(
            &region, full_shared_slots, &silence, 1) ==
            MBOX2_CAPTURE_RING_OK);
    }
    assert(Mbox2PackedCapturePairDrainToTransport(
        &full_pair, &full4, full_slots4, &full5, full_slots5,
        &region, full_shared_slots, 1, 1) ==
        MBOX2_PCM_BRIDGE_CAPTURE_FULL);
    assert(full_pair.read_frame == 0);

    // Playback float frames become packed S24BE at the same absolute times.
    Mbox2PlaybackSlot float_playback_slots[8] = {0};
    Mbox2PackedPlaybackRingState packed_playback_state;
    Mbox2PackedPlaybackSlot packed_playback_slots[8] = {0};
    assert(Mbox2PackedPlaybackRingInit(
        &packed_playback_state, packed_playback_slots, 8, 1));

    Mbox2PlaybackFrame p0 = {
        .sample_time = 100,
        .samples = {0.5f, -0.5f}
    };
    Mbox2PlaybackFrame p1 = {
        .sample_time = 101,
        .samples = {-1.0f, 1.0f}
    };
    assert(Mbox2PlaybackRingWrite(
        &region, float_playback_slots, &p0, 1) == MBOX2_PLAYBACK_RING_OK);
    assert(Mbox2PlaybackRingWrite(
        &region, float_playback_slots, &p1, 1) == MBOX2_PLAYBACK_RING_OK);

    uint32_t missing = 0;
    assert(Mbox2TransportPlaybackReadToPackedS24(
        &region, float_playback_slots,
        &packed_playback_state, packed_playback_slots,
        100, 3, 1, &missing) == MBOX2_PCM_BRIDGE_PARTIAL);
    assert(missing == 1);

    Mbox2PackedPlaybackFrame packed = {0};
    assert(Mbox2PackedPlaybackRingRead(
        &packed_playback_state, packed_playback_slots, 100, 1, &packed) ==
        MBOX2_PACKED_PLAYBACK_RING_OK);
    assert(packed.samples.bytes[0] == 0x40 &&
           packed.samples.bytes[1] == 0x00 &&
           packed.samples.bytes[2] == 0x00);
    assert(packed.samples.bytes[3] == 0xC0 &&
           packed.samples.bytes[4] == 0x00 &&
           packed.samples.bytes[5] == 0x00);

    assert(Mbox2PackedPlaybackRingRead(
        &packed_playback_state, packed_playback_slots, 101, 1, &packed) ==
        MBOX2_PACKED_PLAYBACK_RING_OK);
    assert(packed.samples.bytes[0] == 0x80 &&
           packed.samples.bytes[1] == 0x00 &&
           packed.samples.bytes[2] == 0x00);
    assert(packed.samples.bytes[3] == 0x7F &&
           packed.samples.bytes[4] == 0xFF &&
           packed.samples.bytes[5] == 0xFF);

    assert(Mbox2PackedPlaybackRingRead(
        &packed_playback_state, packed_playback_slots, 102, 1, &packed) ==
        MBOX2_PACKED_PLAYBACK_RING_OK);
    for (uint32_t i = 0; i < MBOX2_PACKED_S24_STEREO_FRAME_BYTES; ++i) {
        assert(packed.samples.bytes[i] == 0);
    }

    return 0;
}
