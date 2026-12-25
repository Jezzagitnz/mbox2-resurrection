#include "mbox2/transport_clock.h"

#include <assert.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdatomic.h>
#include <stdint.h>

typedef struct ClockStressContext {
    Mbox2TransportRegion region;
    atomic_bool start;
    atomic_bool reader_ready;
    atomic_bool done;
    atomic_bool failed;
    atomic_uint valid_reads;
} ClockStressContext;

static void* publish_clock(void* opaque) {
    ClockStressContext* context = (ClockStressContext*)opaque;
    while (!atomic_load_explicit(&context->start, memory_order_acquire)) {
    }

    for (uint64_t sample = 1; sample <= UINT64_C(500000); ++sample) {
        const Mbox2TransportClockResult result =
            Mbox2TransportClockPublish(&context->region, 3, sample, ~sample);
        if (result != MBOX2_TRANSPORT_CLOCK_OK) {
            atomic_store_explicit(&context->failed, true, memory_order_release);
            break;
        }
    }

    atomic_store_explicit(&context->done, true, memory_order_release);
    return NULL;
}

static void* read_clock(void* opaque) {
    ClockStressContext* context = (ClockStressContext*)opaque;

    Mbox2TransportClockSnapshot initial_snapshot = {0};
    if (Mbox2TransportClockRead(&context->region, &initial_snapshot) !=
            MBOX2_TRANSPORT_CLOCK_OK ||
        initial_snapshot.generation != 3 ||
        initial_snapshot.sample_time != 0 ||
        initial_snapshot.host_time != ~UINT64_C(0)) {
        atomic_store_explicit(&context->failed, true, memory_order_release);
    } else {
        atomic_fetch_add_explicit(&context->valid_reads, 1, memory_order_relaxed);
    }
    atomic_store_explicit(&context->reader_ready, true, memory_order_release);

    while (!atomic_load_explicit(&context->start, memory_order_acquire)) {
    }

    do {
        Mbox2TransportClockSnapshot snapshot = {0};
        const Mbox2TransportClockResult result =
            Mbox2TransportClockRead(&context->region, &snapshot);

        if (result == MBOX2_TRANSPORT_CLOCK_OK) {
            if (snapshot.generation != 3 ||
                snapshot.host_time != ~snapshot.sample_time) {
                atomic_store_explicit(&context->failed, true, memory_order_release);
                break;
            }
            atomic_fetch_add_explicit(&context->valid_reads, 1, memory_order_relaxed);
        } else if (result != MBOX2_TRANSPORT_CLOCK_BUSY) {
            atomic_store_explicit(&context->failed, true, memory_order_release);
            break;
        }
    } while (!atomic_load_explicit(&context->done, memory_order_acquire));

    return NULL;
}

int main(void) {
    ClockStressContext context = {0};
    Mbox2AtomicStoreRelease(&context.region.generation, 3);
    atomic_init(&context.start, false);
    atomic_init(&context.reader_ready, false);
    atomic_init(&context.done, false);
    atomic_init(&context.failed, false);
    atomic_init(&context.valid_reads, 0);

    assert(Mbox2TransportClockPublish(&context.region, 3, 0, ~UINT64_C(0)) ==
           MBOX2_TRANSPORT_CLOCK_OK);

    pthread_t writer;
    pthread_t reader;
    assert(pthread_create(&reader, NULL, read_clock, &context) == 0);
    assert(pthread_create(&writer, NULL, publish_clock, &context) == 0);

    while (!atomic_load_explicit(&context.reader_ready, memory_order_acquire)) {
    }
    atomic_store_explicit(&context.start, true, memory_order_release);

    assert(pthread_join(writer, NULL) == 0);
    assert(pthread_join(reader, NULL) == 0);
    assert(!atomic_load_explicit(&context.failed, memory_order_acquire));

    Mbox2TransportClockSnapshot final_snapshot = {0};
    assert(Mbox2TransportClockRead(&context.region, &final_snapshot) ==
           MBOX2_TRANSPORT_CLOCK_OK);
    assert(final_snapshot.generation == 3);
    assert(final_snapshot.sample_time == UINT64_C(500000));
    assert(final_snapshot.host_time == ~UINT64_C(500000));
    assert(atomic_load_explicit(&context.valid_reads, memory_order_relaxed) > 0);

    return 0;
}
