#include "mbox2/hal_audio_bridge.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

enum { kCapacity = 8 };

int main(void) {
    Mbox2TransportRegion region;
    memset(&region, 0, sizeof(region));
    region.capture_capacity_frames = kCapacity;
    region.playback_capacity_frames = kCapacity;
    region.active_capture_channels = 4;
    region.active_playback_channels = 2;
    Mbox2AtomicStoreRelease(&region.generation, 7);

    Mbox2CaptureFrame capture_slots[kCapacity] = {0};
    Mbox2PlaybackSlot playback_slots[kCapacity] = {0};

    const Mbox2CaptureFrame capture_source[2] = {
        {{1.0f, 2.0f, 3.0f, 4.0f}},
        {{5.0f, 6.0f, 7.0f, 8.0f}}
    };
    assert(Mbox2CaptureRingPush(&region, capture_slots,
                                &capture_source[0], 7) == MBOX2_CAPTURE_RING_OK);
    assert(Mbox2CaptureRingPush(&region, capture_slots,
                                &capture_source[1], 7) == MBOX2_CAPTURE_RING_OK);

    float capture_output[12];
    for (unsigned i = 0; i < 12; ++i) capture_output[i] = 99.0f;
    Mbox2HALBridgeTransfer capture =
        Mbox2HALBridgeReadInput(&region, capture_slots, capture_output, 3, 7);
    assert(capture.result == MBOX2_HAL_BRIDGE_PARTIAL);
    assert(capture.frames_transferred == 2);
    assert(capture.frames_silenced == 1);
    const float expected_capture[12] = {
        1, 2, 3, 4, 5, 6, 7, 8, 0, 0, 0, 0
    };
    assert(memcmp(capture_output, expected_capture, sizeof(expected_capture)) == 0);

    const float playback_first[6] = {0.1f, -0.1f, 0.2f, -0.2f, 0.3f, -0.3f};
    Mbox2HALBridgeTransfer playback =
        Mbox2HALBridgeWriteMix(&region, playback_slots, playback_first, 100, 3, 7);
    assert(playback.result == MBOX2_HAL_BRIDGE_OK);
    assert(playback.frames_transferred == 3);

    /* A second WriteMix for the same absolute range overwrites, not appends. */
    const float playback_rewrite[6] = {0.4f, -0.4f, 0.5f, -0.5f, 0.6f, -0.6f};
    playback = Mbox2HALBridgeWriteMix(
        &region, playback_slots, playback_rewrite, 100, 3, 7);
    assert(playback.result == MBOX2_HAL_BRIDGE_OK);
    assert(playback.frames_transferred == 3);

    for (uint64_t i = 0; i < 3; ++i) {
        Mbox2PlaybackFrame frame;
        assert(Mbox2PlaybackRingRead(&region, playback_slots, 100 + i, 7,
                                     &frame) == MBOX2_PLAYBACK_RING_OK);
        assert(frame.samples[0] == playback_rewrite[i * 2]);
        assert(frame.samples[1] == playback_rewrite[i * 2 + 1]);
    }

    /* A newer sample time replaces the same wrapped slot; an older write is rejected. */
    const float future[2] = {0.7f, -0.7f};
    playback = Mbox2HALBridgeWriteMix(&region, playback_slots, future, 108, 1, 7);
    assert(playback.result == MBOX2_HAL_BRIDGE_OK);
    const float stale[2] = {0.8f, -0.8f};
    playback = Mbox2HALBridgeWriteMix(&region, playback_slots, stale, 100, 1, 7);
    assert(playback.result == MBOX2_HAL_BRIDGE_STALE_SAMPLE);
    assert(playback.frames_transferred == 0);

    playback = Mbox2HALBridgeWriteMix(
        &region, playback_slots, future, UINT64_MAX, 2, 7);
    assert(playback.result == MBOX2_HAL_BRIDGE_SAMPLE_TIME_EXHAUSTED);

    playback = Mbox2HALBridgeWriteMix(
        &region, playback_slots, future, 200, 1, 8);
    assert(playback.result == MBOX2_HAL_BRIDGE_STALE_GENERATION);

    float stale_capture[4] = {9, 9, 9, 9};
    capture = Mbox2HALBridgeReadInput(
        &region, capture_slots, stale_capture, 1, 8);
    assert(capture.result == MBOX2_HAL_BRIDGE_STALE_GENERATION);
    assert(capture.frames_silenced == 1);
    for (unsigned i = 0; i < 4; ++i) assert(stale_capture[i] == 0.0f);

    return 0;
}
