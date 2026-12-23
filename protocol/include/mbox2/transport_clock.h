#pragma once

#include "mbox2/transport_abi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MBOX2_TRANSPORT_CLOCK_MAX_READ_ATTEMPTS 3

typedef enum Mbox2TransportClockResult {
    MBOX2_TRANSPORT_CLOCK_OK = 0,
    MBOX2_TRANSPORT_CLOCK_INVALID = 1,
    MBOX2_TRANSPORT_CLOCK_STALE_GENERATION = 2,
    MBOX2_TRANSPORT_CLOCK_BUSY = 3,
    MBOX2_TRANSPORT_CLOCK_SEQUENCE_EXHAUSTED = 4
} Mbox2TransportClockResult;

typedef struct Mbox2TransportClockSnapshot {
    uint64_t generation;
    uint64_t sample_time;
    uint64_t host_time;
} Mbox2TransportClockSnapshot;

/*
 * Single-writer publication of a coherent hardware sample-time/host-time pair.
 * host_time is in the host's absolute-time tick domain (mach_absolute_time on
 * macOS). The writer must publish the sample index and host timestamp for the
 * same USB-frame boundary. Generation fencing rejects late completions.
 *
 * No allocation, locks, waits, or logging. Do not call from a HAL real-time
 * callback; publish from the USB engine/completion side.
 */
static inline Mbox2TransportClockResult
Mbox2TransportClockPublish(Mbox2TransportRegion* region,
                           uint64_t expected_generation,
                           uint64_t sample_time,
                           uint64_t host_time) {
    if (!region) {
        return MBOX2_TRANSPORT_CLOCK_INVALID;
    }

    if (__atomic_load_n(&region->generation, __ATOMIC_ACQUIRE) !=
        expected_generation) {
        return MBOX2_TRANSPORT_CLOCK_STALE_GENERATION;
    }

    const uint64_t sequence =
        __atomic_load_n(&region->hardware_clock_sequence, __ATOMIC_RELAXED);
    if (sequence & UINT64_C(1)) {
        return MBOX2_TRANSPORT_CLOCK_BUSY;
    }
    if (sequence > UINT64_MAX - UINT64_C(2)) {
        return MBOX2_TRANSPORT_CLOCK_SEQUENCE_EXHAUSTED;
    }

    /*
     * Publish the odd marker before any payload stores. A release fence is
     * required here: a release store alone orders earlier operations, not
     * the following payload stores, and a reader could otherwise accept a
     * mixed tuple on a weakly ordered CPU.
     */
    __atomic_store_n(&region->hardware_clock_sequence,
                     sequence + UINT64_C(1), __ATOMIC_RELAXED);
    __atomic_thread_fence(__ATOMIC_RELEASE);
    __atomic_store_n(&region->hardware_clock_generation,
                     expected_generation, __ATOMIC_RELAXED);
    __atomic_store_n(&region->hardware_sample_time,
                     sample_time, __ATOMIC_RELAXED);
    __atomic_store_n(&region->hardware_host_time,
                     host_time, __ATOMIC_RELAXED);

    const int generation_changed =
        __atomic_load_n(&region->generation, __ATOMIC_ACQUIRE) !=
        expected_generation;

    __atomic_store_n(&region->hardware_clock_sequence,
                     sequence + UINT64_C(2), __ATOMIC_RELEASE);

    return generation_changed
        ? MBOX2_TRANSPORT_CLOCK_STALE_GENERATION
        : MBOX2_TRANSPORT_CLOCK_OK;
}

/*
 * Bounded seqlock read for a real-time consumer. A reader never waits for a
 * writer: it retries at most three times and returns BUSY if publication is
 * in progress or repeatedly changes. The caller can retain its last good
 * snapshot rather than block an IO cycle.
 */
static inline Mbox2TransportClockResult
Mbox2TransportClockRead(const Mbox2TransportRegion* region,
                        Mbox2TransportClockSnapshot* snapshot) {
    if (!region || !snapshot) {
        return MBOX2_TRANSPORT_CLOCK_INVALID;
    }

    for (uint32_t attempt = 0;
         attempt < MBOX2_TRANSPORT_CLOCK_MAX_READ_ATTEMPTS;
         ++attempt) {
        const uint64_t before =
            __atomic_load_n(&region->hardware_clock_sequence, __ATOMIC_ACQUIRE);
        if (before & UINT64_C(1)) {
            continue;
        }

        const uint64_t generation_before =
            __atomic_load_n(&region->generation, __ATOMIC_ACQUIRE);
        const uint64_t clock_generation =
            __atomic_load_n(&region->hardware_clock_generation, __ATOMIC_RELAXED);
        const uint64_t sample_time =
            __atomic_load_n(&region->hardware_sample_time, __ATOMIC_RELAXED);
        const uint64_t host_time =
            __atomic_load_n(&region->hardware_host_time, __ATOMIC_RELAXED);
        const uint64_t generation_after =
            __atomic_load_n(&region->generation, __ATOMIC_ACQUIRE);

        /*
         * Keep all snapshot loads before the validating sequence load. An
         * acquire load alone orders later operations, not the earlier payload
         * reads, so the matching acquire fence is essential.
         */
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        const uint64_t after =
            __atomic_load_n(&region->hardware_clock_sequence, __ATOMIC_RELAXED);
        const uint64_t generation_final =
            __atomic_load_n(&region->generation, __ATOMIC_ACQUIRE);

        if (before != after || (after & UINT64_C(1))) {
            continue;
        }
        if (generation_before != generation_after ||
            generation_after != generation_final ||
            clock_generation != generation_final) {
            return MBOX2_TRANSPORT_CLOCK_STALE_GENERATION;
        }

        snapshot->generation = clock_generation;
        snapshot->sample_time = sample_time;
        snapshot->host_time = host_time;
        return MBOX2_TRANSPORT_CLOCK_OK;
    }

    return MBOX2_TRANSPORT_CLOCK_BUSY;
}

#ifdef __cplusplus
} /* extern "C" */
#endif
