#include "mbox2/capture_ring_24.h"

#include <cassert>
#include <cstdint>
#include <cstring>

int main() {
    Mbox2Transport24Region region{};
    Mbox2Packed24CaptureFrame slots[2]{};
    region.capture_capacity_frames = 2;
    __atomic_store_n(&region.generation, UINT64_C(7), __ATOMIC_RELEASE);

    const Mbox2Packed24CaptureFrame a{{0x80,0x00,0x00, 0x7F,0xFF,0xFF,
                                       0x00,0x00,0x01, 0xFF,0xFF,0xFF}};
    const Mbox2Packed24CaptureFrame b{{0x01,0x02,0x03, 0x04,0x05,0x06,
                                       0x07,0x08,0x09, 0x0A,0x0B,0x0C}};
    Mbox2Packed24CaptureFrame out{};

    assert(Mbox2Capture24Pop(&region, slots, &out, 7) == MBOX2_CAPTURE24_EMPTY);
    assert(Mbox2Capture24Push(&region, slots, &a, 7) == MBOX2_CAPTURE24_OK);
    assert(Mbox2Capture24Push(&region, slots, &b, 7) == MBOX2_CAPTURE24_OK);
    assert(Mbox2Capture24Push(&region, slots, &a, 7) == MBOX2_CAPTURE24_FULL);

    assert(Mbox2Capture24Pop(&region, slots, &out, 7) == MBOX2_CAPTURE24_OK);
    assert(std::memcmp(out.bytes, a.bytes, sizeof(a.bytes)) == 0);
    assert(Mbox2Capture24Push(&region, slots, &a, 7) == MBOX2_CAPTURE24_OK);
    assert(Mbox2Capture24Pop(&region, slots, &out, 7) == MBOX2_CAPTURE24_OK);
    assert(std::memcmp(out.bytes, b.bytes, sizeof(b.bytes)) == 0);
    assert(Mbox2Capture24Pop(&region, slots, &out, 7) == MBOX2_CAPTURE24_OK);
    assert(std::memcmp(out.bytes, a.bytes, sizeof(a.bytes)) == 0);
    assert(Mbox2Capture24Pop(&region, slots, &out, 7) == MBOX2_CAPTURE24_EMPTY);

    __atomic_store_n(&region.generation, UINT64_C(8), __ATOMIC_RELEASE);
    assert(Mbox2Capture24Push(&region, slots, &a, 7) == MBOX2_CAPTURE24_STALE_GENERATION);
    assert(Mbox2Capture24Pop(&region, slots, &out, 7) == MBOX2_CAPTURE24_STALE_GENERATION);
    assert(!Mbox2Capture24CapacityIsValid(0));
    assert(!Mbox2Capture24CapacityIsValid(3));
    assert(Mbox2Capture24CapacityIsValid(2));
    return 0;
}
