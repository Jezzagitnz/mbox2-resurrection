#include "mbox2/pcm24.h"

#include <cassert>
#include <cstdint>

int main() {
    const uint8_t zero[] = {0x00, 0x00, 0x00};
    const uint8_t one[] = {0x00, 0x00, 0x01};
    const uint8_t minusOne[] = {0xFF, 0xFF, 0xFF};
    const uint8_t minimum[] = {0x80, 0x00, 0x00};
    const uint8_t maximum[] = {0x7F, 0xFF, 0xFF};

    int32_t decoded = 123;
    assert(mbox2_pcm24_decode_be(zero, &decoded) && decoded == 0);
    assert(mbox2_pcm24_decode_be(one, &decoded) && decoded == 1);
    assert(mbox2_pcm24_decode_be(minusOne, &decoded) && decoded == -1);
    assert(mbox2_pcm24_decode_be(minimum, &decoded) && decoded == MBOX2_PCM24_MIN);
    assert(mbox2_pcm24_decode_be(maximum, &decoded) && decoded == MBOX2_PCM24_MAX);
    assert(!mbox2_pcm24_decode_be(nullptr, &decoded));
    assert(!mbox2_pcm24_decode_be(zero, nullptr));

    const int32_t values[] = {
        MBOX2_PCM24_MIN, -65537, -1, 0, 1, 65537, MBOX2_PCM24_MAX
    };
    for (const int32_t value : values) {
        uint8_t encoded[3] = {};
        assert(mbox2_pcm24_encode_be(value, encoded));
        assert(mbox2_pcm24_decode_be(encoded, &decoded));
        assert(decoded == value);
    }

    uint8_t untouched[] = {0xAA, 0xBB, 0xCC};
    assert(!mbox2_pcm24_encode_be(MBOX2_PCM24_MIN - 1, untouched));
    assert(untouched[0] == 0xAA && untouched[1] == 0xBB && untouched[2] == 0xCC);
    assert(!mbox2_pcm24_encode_be(MBOX2_PCM24_MAX + 1, untouched));
    assert(!mbox2_pcm24_encode_be(0, nullptr));
    return 0;
}
