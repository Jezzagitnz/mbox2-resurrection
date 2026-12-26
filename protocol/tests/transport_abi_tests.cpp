#include "mbox2/transport_abi.h"
#include "mbox2/playback_ring.h"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <limits>

int main() {
    Mbox2TransportRegion region{};
    region.magic = MBOX2_TRANSPORT_MAGIC;
    region.abi_version = MBOX2_TRANSPORT_ABI_VERSION;
    region.header_bytes = static_cast<uint16_t>(sizeof(region));
    region.region_bytes = static_cast<uint32_t>(
        sizeof(region) +
        MBOX2_TRANSPORT_DEFAULT_RING_CAPACITY_FRAMES *
            sizeof(Mbox2CaptureFrame) +
        MBOX2_TRANSPORT_DEFAULT_RING_CAPACITY_FRAMES *
            sizeof(Mbox2PlaybackSlot));
    region.sample_rate = 48000;
    region.active_capture_channels = 2;
    region.active_playback_channels = 2;
    region.capture_capacity_frames = MBOX2_TRANSPORT_DEFAULT_RING_CAPACITY_FRAMES;
    region.playback_capacity_frames = MBOX2_TRANSPORT_DEFAULT_RING_CAPACITY_FRAMES;
    region.capture_ring_offset = sizeof(region);
    region.playback_ring_offset = region.capture_ring_offset +
        region.capture_capacity_frames * sizeof(Mbox2CaptureFrame);

    assert(region.magic == UINT32_C(0x3242584D));
    assert(region.abi_version == 2);
    assert(region.header_bytes == 128);
    assert(region.active_capture_channels <= MBOX2_TRANSPORT_MAX_CAPTURE_CHANNELS);
    assert(region.active_playback_channels <= MBOX2_TRANSPORT_MAX_PLAYBACK_CHANNELS);
    assert(region.capture_ring_offset >= region.header_bytes);
    assert(region.playback_ring_offset > region.capture_ring_offset);
    assert(region.region_bytes >= region.playback_ring_offset +
        region.playback_capacity_frames * sizeof(Mbox2PlaybackSlot));

    // The shared ABI stores monotonically increasing counters, not wrapped indices.
    Mbox2AtomicStoreRelease(&region.capture_write_frame, 257);
    assert(Mbox2AtomicLoadAcquire(&region.capture_write_frame) == 257);

    // A generation change invalidates stale ring contents after a restart.
    Mbox2AtomicStoreRelease(&region.generation, 9);
    assert(Mbox2AtomicLoadAcquire(&region.generation) == 9);

    // Validate the chosen power-of-two default without imposing it on all future capacities.
    const uint32_t capacity = MBOX2_TRANSPORT_DEFAULT_RING_CAPACITY_FRAMES;
    assert(capacity != 0 && (capacity & (capacity - 1)) == 0);

    Mbox2CaptureFrame capture{};
    Mbox2PlaybackFrame playback{};
    capture.samples[0] = 0.25f;
    capture.samples[3] = -0.25f;
    playback.sample_time = 123456;
    playback.samples[0] = 0.5f;
    playback.samples[1] = -0.5f;
    assert(capture.samples[3] == -0.25f);
    assert(playback.sample_time == 123456);
    assert(playback.samples[1] == -0.5f);

    return 0;
}
