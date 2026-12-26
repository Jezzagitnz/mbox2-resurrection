#include "mbox2/pcm_conversion.h"
#include "mbox2/packed_s24_playback_ring.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <string.h>

static void assert_bytes(const uint8_t actual[3],
                         uint8_t a, uint8_t b, uint8_t c) {
    assert(actual[0] == a);
    assert(actual[1] == b);
    assert(actual[2] == c);
}

int main(void) {
    const uint8_t minimum[3] = {0x80, 0x00, 0x00};
    const uint8_t maximum[3] = {0x7F, 0xFF, 0xFF};
    const uint8_t positive_half[3] = {0x40, 0x00, 0x00};
    const uint8_t negative_half[3] = {0xC0, 0x00, 0x00};
    const uint8_t positive_one_lsb[3] = {0x00, 0x00, 0x01};
    const uint8_t negative_one_lsb[3] = {0xFF, 0xFF, 0xFF};

    assert(Mbox2S24_3BEToFloat32(minimum) == -1.0f);
    assert(Mbox2S24_3BEToFloat32(positive_half) == 0.5f);
    assert(Mbox2S24_3BEToFloat32(negative_half) == -0.5f);
    assert(Mbox2S24_3BEToFloat32(positive_one_lsb) ==
           (1.0f / 8388608.0f));
    assert(Mbox2S24_3BEToFloat32(negative_one_lsb) ==
           (-1.0f / 8388608.0f));
    assert(Mbox2S24_3BEToFloat32(maximum) ==
           (8388607.0f / 8388608.0f));

    uint8_t encoded[3] = {0};
    assert(Mbox2Float32ToS24_3BE(-1.0f, encoded));
    assert_bytes(encoded, 0x80, 0x00, 0x00);
    assert(Mbox2Float32ToS24_3BE(1.0f, encoded));
    assert_bytes(encoded, 0x7F, 0xFF, 0xFF);
    assert(Mbox2Float32ToS24_3BE(0.5f, encoded));
    assert_bytes(encoded, 0x40, 0x00, 0x00);
    assert(Mbox2Float32ToS24_3BE(-0.5f, encoded));
    assert_bytes(encoded, 0xC0, 0x00, 0x00);
    assert(Mbox2Float32ToS24_3BE(0.0f, encoded));
    assert_bytes(encoded, 0x00, 0x00, 0x00);

    // Half-LSB values round away from zero.
    const float half_lsb = 1.0f / 16777216.0f;
    assert(Mbox2Float32ToS24_3BE(half_lsb, encoded));
    assert_bytes(encoded, 0x00, 0x00, 0x01);
    assert(Mbox2Float32ToS24_3BE(-half_lsb, encoded));
    assert_bytes(encoded, 0xFF, 0xFF, 0xFF);

    // NaN is silence; infinities saturate safely.
    assert(Mbox2Float32ToS24_3BE(NAN, encoded));
    assert_bytes(encoded, 0x00, 0x00, 0x00);
    assert(Mbox2Float32ToS24_3BE(INFINITY, encoded));
    assert_bytes(encoded, 0x7F, 0xFF, 0xFF);
    assert(Mbox2Float32ToS24_3BE(-INFINITY, encoded));
    assert_bytes(encoded, 0x80, 0x00, 0x00);
    assert(!Mbox2Float32ToS24_3BE(0.0f, NULL));

    // Capture conversion preserves channel order and packed S24 values.
    Mbox2PackedS24QuadFrame quad = {{
        0x80, 0x00, 0x00,  // analogue L = -1.0
        0x7F, 0xFF, 0xFF,  // analogue R = maximum positive
        0x40, 0x00, 0x00,  // S/PDIF L = +0.5
        0xC0, 0x00, 0x00   // S/PDIF R = -0.5
    }};
    Mbox2CaptureFrame capture = {0};
    Mbox2PackedS24QuadToCaptureFrame(&quad, &capture);
    assert(capture.samples[0] == -1.0f);
    assert(capture.samples[1] == (8388607.0f / 8388608.0f));
    assert(capture.samples[2] == 0.5f);
    assert(capture.samples[3] == -0.5f);

    Mbox2PackedS24QuadFrame quad_round_trip = {0};
    Mbox2CaptureFrameToPackedS24Quad(&capture, &quad_round_trip);
    assert(memcmp(&quad, &quad_round_trip, sizeof(quad)) == 0);

    // Playback conversion preserves absolute sample time and stereo order.
    Mbox2PlaybackFrame playback = {
        .sample_time = UINT64_C(123456),
        .samples = {-1.0f, 1.0f}
    };
    Mbox2PackedPlaybackFrame packed_playback = {0};
    assert(Mbox2PlaybackFrameToPackedS24Stereo(
        &playback, &packed_playback));
    assert(packed_playback.sample_time == playback.sample_time);
    assert_bytes(&packed_playback.samples.bytes[0], 0x80, 0x00, 0x00);
    assert_bytes(&packed_playback.samples.bytes[3], 0x7F, 0xFF, 0xFF);

    Mbox2PlaybackFrame playback_round_trip = {0};
    Mbox2PackedS24StereoToPlaybackFrame(
        &packed_playback, &playback_round_trip);
    assert(playback_round_trip.sample_time == playback.sample_time);
    assert(playback_round_trip.samples[0] == -1.0f);
    assert(playback_round_trip.samples[1] ==
           (8388607.0f / 8388608.0f));

    // Exercise changing values in each capture channel across a sequence,
    // including low-bit differences and both signs.
    for (int32_t i = 0; i < 4096; ++i) {
        Mbox2PackedS24QuadFrame source = {0};
        Mbox2PackedS24QuadFrame restored = {0};
        Mbox2CaptureFrame converted = {0};
        for (uint32_t channel = 0; channel < 4; ++channel) {
            const int32_t value = (i * 7919 + (int32_t)channel * 104729)
                                  % 16777216 - 8388608;
            assert(Mbox2S24_3BEEncode(
                value, &source.bytes[channel * MBOX2_PACKED_S24_BYTES_PER_SAMPLE]));
        }
        Mbox2PackedS24QuadToCaptureFrame(&source, &converted);
        Mbox2CaptureFrameToPackedS24Quad(&converted, &restored);
        assert(memcmp(&source, &restored, sizeof(source)) == 0);
    }

    // Playback preserves sample times and channel order across a sequence.
    for (uint64_t i = 0; i < 4096; ++i) {
        Mbox2PlaybackFrame source = {
            .sample_time = UINT64_C(1000000) + i,
            .samples = {(float)i / 8388608.0f, -(float)(i + 1) / 8388608.0f}
        };
        Mbox2PackedPlaybackFrame packed = {0};
        Mbox2PlaybackFrame restored = {0};
        assert(Mbox2PlaybackFrameToPackedS24Stereo(&source, &packed));
        Mbox2PackedS24StereoToPlaybackFrame(&packed, &restored);
        assert(restored.sample_time == source.sample_time);
        assert(restored.samples[0] == source.samples[0]);
        assert(restored.samples[1] == source.samples[1]);
    }

    // Every signed 24-bit integer is exactly representable after scaling
    // by 2^-23 in float32. Verify the entire wire domain, including the
    // low eight bits that distinguish genuine 24-bit capture.
    for (int32_t value = MBOX2_S24_3BE_MIN;
         value <= MBOX2_S24_3BE_MAX; ++value) {
        uint8_t original[3];
        uint8_t round_trip[3];
        assert(Mbox2S24_3BEEncode(value, original));
        const float sample = Mbox2S24_3BEToFloat32(original);
        assert(Mbox2Float32ToS24_3BE(sample, round_trip));
        assert(memcmp(original, round_trip, sizeof(original)) == 0);
    }

    return 0;
}
