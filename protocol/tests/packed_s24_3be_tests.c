#include "mbox2/packed_s24_3be.h"

#include <assert.h>
#include <stdint.h>

static void check_round_trip(int32_t value,
                             uint8_t b0, uint8_t b1, uint8_t b2) {
    uint8_t bytes[3] = {0, 0, 0};
    assert(Mbox2S24_3BEEncode(value, bytes));
    assert(bytes[0] == b0);
    assert(bytes[1] == b1);
    assert(bytes[2] == b2);
    assert(Mbox2S24_3BEDecode(bytes) == value);
}

int main(void) {
    check_round_trip(0, 0x00, 0x00, 0x00);
    check_round_trip(1, 0x00, 0x00, 0x01);
    check_round_trip(-1, 0xFF, 0xFF, 0xFF);
    check_round_trip(MBOX2_S24_3BE_MAX, 0x7F, 0xFF, 0xFF);
    check_round_trip(MBOX2_S24_3BE_MIN, 0x80, 0x00, 0x00);
    check_round_trip(-8388607, 0x80, 0x00, 0x01);

    const uint8_t positive_sign_boundary[3] = {0x7F, 0xFF, 0xFF};
    const uint8_t negative_sign_boundary[3] = {0x80, 0x00, 0x00};
    assert(Mbox2S24_3BEDecode(positive_sign_boundary) == 8388607);
    assert(Mbox2S24_3BEDecode(negative_sign_boundary) == -8388608);

    uint8_t bytes[3] = {0xAA, 0xBB, 0xCC};
    assert(!Mbox2S24_3BEEncode(-8388609, bytes));
    assert(bytes[0] == 0xAA && bytes[1] == 0xBB && bytes[2] == 0xCC);
    assert(!Mbox2S24_3BEEncode(8388608, bytes));
    assert(!Mbox2S24_3BEEncode(0, 0));

    return 0;
}
