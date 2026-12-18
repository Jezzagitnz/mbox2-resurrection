#include "Mbox2SharedTransport.hpp"
#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>

using namespace mbox2_transport;

int main() {
    auto *t = new SharedTransport{};
    initialise(t, 7);
    assert(validate(t, sizeof(*t)));
    assert(!validate(t, sizeof(*t) - 1));

    std::array<uint8_t, kCaptureFrameBytes> in{};
    std::array<uint8_t, kCaptureFrameBytes> out{};
    for (uint32_t i = 0; i < in.size(); ++i) in[i] = static_cast<uint8_t>(i * 13 + 5);

    assert(!capture_pop(t, out.data()));
    assert(capture_push(t, in.data()));
    assert(capture_pop(t, out.data()));
    assert(std::memcmp(in.data(), out.data(), in.size()) == 0);
    assert(!capture_pop(t, out.data()));

    for (uint32_t i = 0; i < kRingFrames; ++i)
        assert(capture_push(t, in.data()));
    assert(!capture_push(t, in.data()));
    assert(__atomic_load_n(&t->capture.overrun_count, __ATOMIC_RELAXED) == 1);
    for (uint32_t i = 0; i < kRingFrames; ++i)
        assert(capture_pop(t, out.data()));
    assert(!capture_pop(t, out.data()));

    std::array<uint8_t, kPlaybackFrameBytes> play_in{{0x01,0x02,0x03,0x04,0x05,0x06}};
    std::array<uint8_t, kPlaybackFrameBytes> play_out{};
    assert(!playback_read_at(t, 100, play_out.data()));
    assert(playback_write_at(t, 100, play_in.data()));
    assert(playback_read_at(t, 100, play_out.data()));
    assert(std::memcmp(play_in.data(), play_out.data(), play_in.size()) == 0);
    assert(!playback_read_at(t, 101, play_out.data()));

    // A later sample time aliases the same slot and invalidates the old time.
    assert(playback_write_at(t, 100 + kRingFrames, play_in.data()));
    assert(!playback_read_at(t, 100, play_out.data()));
    assert(playback_read_at(t, 100 + kRingFrames, play_out.data()));
    assert(!playback_write_at(t, std::numeric_limits<uint64_t>::max(), play_in.data()));

    delete t;
    std::puts("PASS: ABI validation, capture FIFO bounds/order, playback sample-time lookup and overwrite detection");
    return 0;
}
