#include "mbox2/transport_layout.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static Mbox2TransportRegion valid_region(void) {
    Mbox2TransportRegion region;
    memset(&region, 0, sizeof(region));
    region.magic = MBOX2_TRANSPORT_MAGIC;
    region.abi_version = MBOX2_TRANSPORT_ABI_VERSION;
    region.header_bytes = (uint16_t)sizeof(Mbox2TransportRegion);
    region.capture_capacity_frames = 8;
    region.playback_capacity_frames = 8;
    region.active_capture_channels = 4;
    region.active_playback_channels = 2;
    region.sample_rate = 48000;
    region.capture_ring_offset = 128;
    region.playback_ring_offset = 256;
    region.region_bytes = 448;
    return region;
}

int main(void) {
    Mbox2TransportRegion region = valid_region();
    assert(Mbox2TransportLayoutValidate(&region, 448) ==
           MBOX2_TRANSPORT_LAYOUT_OK);

    assert(Mbox2TransportLayoutValidate(NULL, 448) ==
           MBOX2_TRANSPORT_LAYOUT_NULL);

    /* Never inspect a header that does not fit in the supplied mapping. */
    assert(Mbox2TransportLayoutValidate(&region, sizeof(region) - 1) ==
           MBOX2_TRANSPORT_LAYOUT_BAD_REGION_SIZE);

    region.magic = 0;
    assert(Mbox2TransportLayoutValidate(&region, 448) ==
           MBOX2_TRANSPORT_LAYOUT_BAD_MAGIC);
    region = valid_region();

    region.abi_version++;
    assert(Mbox2TransportLayoutValidate(&region, 448) ==
           MBOX2_TRANSPORT_LAYOUT_BAD_VERSION);
    region = valid_region();

    region.header_bytes--;
    assert(Mbox2TransportLayoutValidate(&region, 448) ==
           MBOX2_TRANSPORT_LAYOUT_BAD_HEADER_SIZE);
    region = valid_region();

    assert(Mbox2TransportLayoutValidate(&region, 431) ==
           MBOX2_TRANSPORT_LAYOUT_BAD_REGION_SIZE);
    region.region_bytes = 431;
    assert(Mbox2TransportLayoutValidate(&region, 448) ==
           MBOX2_TRANSPORT_LAYOUT_BAD_PLAYBACK_OFFSET);
    region = valid_region();

    region.active_capture_channels = 5;
    assert(Mbox2TransportLayoutValidate(&region, 448) ==
           MBOX2_TRANSPORT_LAYOUT_BAD_CHANNEL_COUNT);
    region = valid_region();

    region.sample_rate = 96000;
    assert(Mbox2TransportLayoutValidate(&region, 448) ==
           MBOX2_TRANSPORT_LAYOUT_BAD_SAMPLE_RATE);
    region = valid_region();

    region.capture_capacity_frames = 7;
    assert(Mbox2TransportLayoutValidate(&region, 448) ==
           MBOX2_TRANSPORT_LAYOUT_BAD_CAPTURE_CAPACITY);
    region = valid_region();

    region.playback_capacity_frames = 3;
    assert(Mbox2TransportLayoutValidate(&region, 448) ==
           MBOX2_TRANSPORT_LAYOUT_BAD_PLAYBACK_CAPACITY);
    region = valid_region();

    region.capture_ring_offset = 106;
    assert(Mbox2TransportLayoutValidate(&region, 448) ==
           MBOX2_TRANSPORT_LAYOUT_BAD_CAPTURE_OFFSET);
    region = valid_region();

    region.playback_ring_offset = 236;
    assert(Mbox2TransportLayoutValidate(&region, 448) ==
           MBOX2_TRANSPORT_LAYOUT_BAD_PLAYBACK_OFFSET);
    region = valid_region();

    region.playback_ring_offset = 136;
    assert(Mbox2TransportLayoutValidate(&region, 448) ==
           MBOX2_TRANSPORT_LAYOUT_RING_OVERLAP);

    puts("transport layout validation tests passed");
    return 0;
}
