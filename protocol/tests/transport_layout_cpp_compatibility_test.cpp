#include "mbox2/transport_layout.h"

#include <cassert>
#include <cstdint>
#include <cstring>

int main() {
    Mbox2TransportRegion region{};
    region.magic = MBOX2_TRANSPORT_MAGIC;
    region.abi_version = MBOX2_TRANSPORT_ABI_VERSION;
    region.header_bytes = static_cast<uint16_t>(sizeof(Mbox2TransportRegion));
    region.region_bytes = 448;
    region.sample_rate = 44100;
    region.active_capture_channels = 4;
    region.active_playback_channels = 2;
    region.capture_capacity_frames = 8;
    region.playback_capacity_frames = 8;
    region.capture_ring_offset = 128;
    region.playback_ring_offset = 256;

    assert(Mbox2TransportLayoutValidate(&region, 448) ==
           MBOX2_TRANSPORT_LAYOUT_OK);
    return 0;
}
