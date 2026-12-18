#include "mbox2/playback_ring_24.h"

#include <cassert>
#include <cstdint>
#include <cstring>

static Mbox2Packed24PlaybackFrame makeFrame(uint64_t time, uint8_t seed) {
    Mbox2Packed24PlaybackFrame f{};
    f.sample_time = time;
    for (unsigned i = 0; i < sizeof(f.bytes); ++i) {
        f.bytes[i] = static_cast<uint8_t>(seed + i);
    }
    return f;
}

int main() {
    Mbox2Transport24Region region{};
    Mbox2Playback24Slot slots[4]{};
    region.playback_capacity_frames = 4;
    __atomic_store_n(&region.generation, UINT64_C(11), __ATOMIC_RELEASE);

    Mbox2Packed24PlaybackFrame out{};
    assert(Mbox2Playback24Read(&region, slots, 10, 11, &out) == MBOX2_PLAYBACK24_MISSING);

    const auto a = makeFrame(10, 0x10);
    const auto b = makeFrame(11, 0x20);
    const auto c = makeFrame(12, 0x30);
    assert(Mbox2Playback24Write(&region, slots, &a, 11) == MBOX2_PLAYBACK24_OK);
    assert(Mbox2Playback24Write(&region, slots, &b, 11) == MBOX2_PLAYBACK24_OK);
    assert(Mbox2Playback24Write(&region, slots, &c, 11) == MBOX2_PLAYBACK24_OK);

    assert(Mbox2Playback24Read(&region, slots, 10, 11, &out) == MBOX2_PLAYBACK24_OK);
    assert(std::memcmp(out.bytes, a.bytes, sizeof(a.bytes)) == 0);
    assert(Mbox2Playback24Read(&region, slots, 11, 11, &out) == MBOX2_PLAYBACK24_OK);
    assert(std::memcmp(out.bytes, b.bytes, sizeof(b.bytes)) == 0);
    assert(Mbox2Playback24Read(&region, slots, 12, 11, &out) == MBOX2_PLAYBACK24_OK);
    assert(std::memcmp(out.bytes, c.bytes, sizeof(c.bytes)) == 0);
    assert(Mbox2Playback24Read(&region, slots, 13, 11, &out) == MBOX2_PLAYBACK24_MISSING);

    // Same sample time may be replaced by the serialized writer.
    const auto replacement = makeFrame(10, 0x40);
    assert(Mbox2Playback24Write(&region, slots, &replacement, 11) == MBOX2_PLAYBACK24_OK);
    assert(Mbox2Playback24Read(&region, slots, 10, 11, &out) == MBOX2_PLAYBACK24_OK);
    assert(std::memcmp(out.bytes, replacement.bytes, sizeof(replacement.bytes)) == 0);

    // A delayed sample must not overwrite a newer sample with the same slot.
    const auto newer = makeFrame(22, 0x50);
    const auto older = makeFrame(18, 0x60);
    assert(Mbox2Playback24Write(&region, slots, &newer, 11) == MBOX2_PLAYBACK24_OK);
    assert(Mbox2Playback24Write(&region, slots, &older, 11) == MBOX2_PLAYBACK24_STALE_SAMPLE);
    assert(Mbox2Playback24Read(&region, slots, 22, 11, &out) == MBOX2_PLAYBACK24_OK);
    assert(std::memcmp(out.bytes, newer.bytes, sizeof(newer.bytes)) == 0);

    __atomic_store_n(&region.generation, UINT64_C(12), __ATOMIC_RELEASE);
    assert(Mbox2Playback24Read(&region, slots, 22, 11, &out) ==
           MBOX2_PLAYBACK24_STALE_GENERATION);
    assert(Mbox2Playback24Write(&region, slots, &newer, 11) ==
           MBOX2_PLAYBACK24_STALE_GENERATION);
    assert(!Mbox2Playback24CapacityIsValid(1));
    assert(!Mbox2Playback24CapacityIsValid(3));
    assert(Mbox2Playback24CapacityIsValid(4));
    return 0;
}
