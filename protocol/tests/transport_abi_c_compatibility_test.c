#include "mbox2/transport_abi.h"

#include <stddef.h>
#include <stdint.h>

_Static_assert(offsetof(Mbox2TransportRegion, generation) == 16,
               "C ABI generation offset changed");
_Static_assert(offsetof(Mbox2TransportRegion, capture_write_frame) == 40,
               "C ABI capture counter offset changed");
_Static_assert(offsetof(Mbox2TransportRegion, hardware_sample_time) == 56,
               "C ABI hardware sample-time offset changed");
_Static_assert(offsetof(Mbox2TransportRegion, hardware_clock_sequence) == 64,
               "C ABI hardware clock sequence offset changed");
_Static_assert(offsetof(Mbox2TransportRegion, hardware_clock_generation) == 72,
               "C ABI hardware clock generation offset changed");
_Static_assert(offsetof(Mbox2TransportRegion, hardware_host_time) == 80,
               "C ABI hardware host-time offset changed");
_Static_assert(sizeof(Mbox2TransportRegion) == 128,
               "C ABI header size changed");

int main(void) {
    Mbox2TransportRegion region = {0};
    region.magic = MBOX2_TRANSPORT_MAGIC;
    region.abi_version = MBOX2_TRANSPORT_ABI_VERSION;
    region.active_capture_channels = 2;
    return (region.magic == UINT32_C(0x3242584D) &&
            region.active_capture_channels <= MBOX2_TRANSPORT_MAX_CAPTURE_CHANNELS)
        ? 0 : 1;
}
