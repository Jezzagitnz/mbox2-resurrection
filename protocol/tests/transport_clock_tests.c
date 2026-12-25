#include "mbox2/transport_clock.h"

#include <assert.h>
#include <stdint.h>

int main(void) {
    Mbox2TransportRegion region = {0};
    Mbox2TransportClockSnapshot snapshot = {0};

    Mbox2AtomicStoreRelease(&region.generation, 7);

    assert(Mbox2TransportClockPublish(&region, 7, 123456, 987654) ==
           MBOX2_TRANSPORT_CLOCK_OK);
    assert(region.hardware_clock_sequence == 2);

    assert(Mbox2TransportClockRead(&region, &snapshot) ==
           MBOX2_TRANSPORT_CLOCK_OK);
    assert(snapshot.generation == 7);
    assert(snapshot.sample_time == 123456);
    assert(snapshot.host_time == 987654);

    Mbox2AtomicStoreRelease(&region.generation, 8);
    assert(Mbox2TransportClockRead(&region, &snapshot) ==
           MBOX2_TRANSPORT_CLOCK_STALE_GENERATION);
    assert(Mbox2TransportClockPublish(&region, 7, 200000, 300000) ==
           MBOX2_TRANSPORT_CLOCK_STALE_GENERATION);

    assert(Mbox2TransportClockPublish(&region, 8, 0, 0) ==
           MBOX2_TRANSPORT_CLOCK_OK);
    assert(Mbox2TransportClockRead(&region, &snapshot) ==
           MBOX2_TRANSPORT_CLOCK_OK);
    assert(snapshot.generation == 8);
    assert(snapshot.sample_time == 0);
    assert(snapshot.host_time == 0);

    __atomic_store_n(&region.hardware_clock_sequence, 5, __ATOMIC_RELEASE);
    assert(Mbox2TransportClockRead(&region, &snapshot) ==
           MBOX2_TRANSPORT_CLOCK_BUSY);
    assert(Mbox2TransportClockPublish(&region, 8, 1, 1) ==
           MBOX2_TRANSPORT_CLOCK_BUSY);

    __atomic_store_n(&region.hardware_clock_sequence, UINT64_MAX - 1,
                     __ATOMIC_RELEASE);
    assert(Mbox2TransportClockPublish(&region, 8, 1, 1) ==
           MBOX2_TRANSPORT_CLOCK_SEQUENCE_EXHAUSTED);

    assert(Mbox2TransportClockRead(NULL, &snapshot) ==
           MBOX2_TRANSPORT_CLOCK_INVALID);
    assert(Mbox2TransportClockRead(&region, NULL) ==
           MBOX2_TRANSPORT_CLOCK_INVALID);
    assert(Mbox2TransportClockPublish(NULL, 8, 1, 1) ==
           MBOX2_TRANSPORT_CLOCK_INVALID);

    return 0;
}
