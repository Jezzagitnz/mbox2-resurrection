#include "mbox2/usb_packet_ring_adapter.h"

#include <assert.h>
#include <stdint.h>
#include <string.h>

static void test_capture_completion(void) {
    Mbox2PackedCapturePairState pair;
    Mbox2PackedCaptureRingState ring4 = {0}, ring5 = {0};
    Mbox2PackedS24StereoFrame slots4[16] = {0}, slots5[16] = {0};
    assert(Mbox2PackedCapturePairInit(&pair, &ring4, &ring5, 16, 7));

    uint8_t payload[24] = {
        0x80, 0, 0, 0x40, 0, 0,
        0x7f, 0xff, 0xff, 0xc0, 0, 0,
        0x20, 0, 0, 0xe0, 0, 0,
        0x10, 0, 0, 0xf0, 0, 0
    };
    Mbox2AdaptiveReadCaptureCompletion completion = {
        .generation = 7,
        .transfer_status = 0,
        .payload_bytes = sizeof(payload),
        .frames = {
            {.offset = 0, .requested_bytes = 12, .transferred_bytes = 12,
             .expected_sample_frames = 2, .status = 0},
            {.offset = 12, .requested_bytes = 12, .transferred_bytes = 6,
             .expected_sample_frames = 2, .status = 0}
        }
    };
    uint32_t zeroFilled = 0;
    assert(Mbox2AdaptiveReadCompletionPushCaptureRing(
        &pair, &ring4, slots4, &completion, payload, sizeof(payload),
        7, &zeroFilled) == MBOX2_USB_RING_ADAPTER_PARTIAL);
    assert(zeroFilled == 1);
    assert(ring4.write_frame == 4);

    Mbox2PackedCapturePairState read_pair = pair;
    // Use the paired API only after both interfaces have corresponding data.
    assert(Mbox2PackedCaptureRingPush(
        &read_pair, &ring5, slots5,
        &(Mbox2PackedS24StereoFrame){{1, 2, 3, 4, 5, 6}}, 7) ==
        MBOX2_PACKED_CAPTURE_OK);
    assert(Mbox2PackedCaptureRingPush(
        &read_pair, &ring5, slots5,
        &(Mbox2PackedS24StereoFrame){{7, 8, 9, 10, 11, 12}}, 7) ==
        MBOX2_PACKED_CAPTURE_OK);
    assert(Mbox2PackedCaptureRingPush(
        &read_pair, &ring5, slots5,
        &(Mbox2PackedS24StereoFrame){{13, 14, 15, 16, 17, 18}}, 7) ==
        MBOX2_PACKED_CAPTURE_OK);
    assert(Mbox2PackedCaptureRingPush(
        &read_pair, &ring5, slots5,
        &(Mbox2PackedS24StereoFrame){{19, 20, 21, 22, 23, 24}}, 7) ==
        MBOX2_PACKED_CAPTURE_OK);
    Mbox2PackedS24QuadFrame quad[4] = {0};
    assert(Mbox2PackedCapturePairRead(
        &pair, &ring4, slots4, &ring5, slots5, quad, 4, 7) ==
        MBOX2_PACKED_CAPTURE_OK);
    assert(quad[0].bytes[0] == 0x80 && quad[0].bytes[6] == 1);
    assert(quad[2].bytes[0] == 0x20 && quad[2].bytes[6] == 13);
    assert(quad[3].bytes[0] == 0 && quad[3].bytes[1] == 0);

    // A per-frame error preserves timing by publishing a silent USB frame.
    uint8_t error_payload[18] = {
        0x20, 0, 0, 0xe0, 0, 0,
        0x10, 0, 0, 0xf0, 0, 0,
        0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff
    };
    Mbox2AdaptiveReadCaptureCompletion errored = {
        .generation = 7,
        .transfer_status = 0,
        .payload_bytes = sizeof(error_payload),
        .frames = {
            {.offset = 0, .requested_bytes = 12, .transferred_bytes = 7,
             .expected_sample_frames = 2, .status = 0},
            {.offset = 12, .requested_bytes = 6, .transferred_bytes = 6,
             .expected_sample_frames = 1, .status = 0xE00002BC}
        }
    };
    assert(Mbox2AdaptiveReadCompletionPushCaptureRing(
        &pair, &ring4, slots4, &errored, error_payload,
        sizeof(error_payload), 7, &zeroFilled) ==
        MBOX2_USB_RING_ADAPTER_PARTIAL);
    assert(zeroFilled == 2);
    assert(slots4[5].bytes[0] == 0x10 && slots4[5].bytes[1] == 0 &&
           slots4[5].bytes[5] == 0);
    assert(slots4[6].bytes[0] == 0 && slots4[6].bytes[5] == 0);

    // Overlapping transaction offsets are malformed and must not write.
    Mbox2AdaptiveReadCaptureCompletion overlapping = completion;
    overlapping.frames[1].offset = 6;
    const uint64_t write_before_invalid = ring4.write_frame;
    assert(Mbox2AdaptiveReadCompletionPushCaptureRing(
        &pair, &ring4, slots4, &overlapping, payload, sizeof(payload),
        7, &zeroFilled) == MBOX2_USB_RING_ADAPTER_INVALID);
    assert(ring4.write_frame == write_before_invalid);

    // Capacity preflight rejects the entire request, not half of it.
    Mbox2PackedCapturePairState full_pair;
    Mbox2PackedCaptureRingState full4 = {0}, full5 = {0};
    Mbox2PackedS24StereoFrame full_slots4[2] = {0};
    assert(Mbox2PackedCapturePairInit(&full_pair, &full4, &full5, 2, 9));
    Mbox2AdaptiveReadCaptureCompletion full = completion;
    full.generation = 9;
    assert(Mbox2AdaptiveReadCompletionPushCaptureRing(
        &full_pair, &full4, full_slots4, &full, payload, sizeof(payload),
        9, &zeroFilled) == MBOX2_USB_RING_ADAPTER_CAPTURE_FULL);
    assert(full4.write_frame == 0);
}

static void test_playback_packet(void) {
    Mbox2PackedPlaybackRingState state;
    Mbox2PackedPlaybackSlot slots[8] = {0};
    assert(Mbox2PackedPlaybackRingInit(&state, slots, 8, 3));
    Mbox2PackedPlaybackFrame f0 = {
        .sample_time = 20, .samples = {{0x80, 0, 0, 0x40, 0, 0}}
    };
    Mbox2PackedPlaybackFrame f1 = {
        .sample_time = 21, .samples = {{0x7f, 0xff, 0xff, 0xc0, 0, 0}}
    };
    assert(Mbox2PackedPlaybackRingWrite(&state, slots, &f0, 3) ==
        MBOX2_PACKED_PLAYBACK_RING_OK);
    assert(Mbox2PackedPlaybackRingWrite(&state, slots, &f1, 3) ==
        MBOX2_PACKED_PLAYBACK_RING_OK);

    uint8_t packet[18];
    memset(packet, 0xaa, sizeof(packet));
    uint32_t missing = 0;
    assert(Mbox2PackedPlaybackRingCopyUSBPacket(
        &state, slots, 20, 3, 3, packet, sizeof(packet), &missing) ==
        MBOX2_USB_RING_ADAPTER_PARTIAL);
    assert(missing == 1);
    const uint8_t expected[18] = {
        0x80, 0, 0, 0x40, 0, 0,
        0x7f, 0xff, 0xff, 0xc0, 0, 0,
        0, 0, 0, 0, 0, 0
    };
    assert(memcmp(packet, expected, sizeof(expected)) == 0);

    assert(Mbox2PackedPlaybackRingCopyUSBPacket(
        &state, slots, 20, 3, 3, packet, 17, &missing) ==
        MBOX2_USB_RING_ADAPTER_INVALID);
    assert(Mbox2PackedPlaybackRingCopyUSBPacket(
        &state, slots, 20, 3, 4, packet, sizeof(packet), &missing) ==
        MBOX2_USB_RING_ADAPTER_STALE_GENERATION);
}

int main(void) {
    test_capture_completion();
    test_playback_packet();
    return 0;
}
