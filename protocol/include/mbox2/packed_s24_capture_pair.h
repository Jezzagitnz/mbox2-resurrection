#pragma once

/*
 * Engine-private packed S24_3BE capture rings for the two Mbox 2 input pairs.
 *
 * Each interface has one single-producer ring. Both rings share one
 * consumer-owned sample-frame cursor, so interface 4 and interface 5 cannot
 * acquire independent read offsets. The pair reader consumes the same
 * absolute sample-frame range from both interfaces.
 *
 * This is not the float32 transport ABI. It keeps USB capture bytes packed
 * until a later, separately chosen HAL/shared-memory boundary.
 *
 * A short/missing USB packet is expanded to the expected sample-frame count
 * with zero samples by PushIsochPacket, matching original AdaptiveRead's
 * zero-fill-and-report-underrun behaviour. If a packet push returns FULL,
 * stop both capture producers and restart them under a new generation; do
 * not continue the same generation and silently compress the sample timeline.
 */

#include "mbox2/packed_s24_frames.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define MBOX2_CAPTURE_MAX_SAMPLE_FRAMES_PER_USB_PACKET 49

static inline bool
Mbox2PackedCaptureRingAtomicsAreLockFree(void) {
    uint64_t probe = 0;
    return __atomic_is_lock_free(sizeof(probe), &probe);
}

/* One shared read cursor is the invariant that keeps both pairs aligned. */
typedef struct Mbox2PackedCapturePairState {
    uint32_t capacity_frames;
    uint32_t reserved;
    uint64_t generation;
    uint64_t read_frame;
} Mbox2PackedCapturePairState;

typedef struct Mbox2PackedCaptureRingState {
    uint64_t write_frame;
    uint64_t overrun_events;
    uint64_t underrun_events;
} Mbox2PackedCaptureRingState;

typedef enum Mbox2PackedCaptureResult {
    MBOX2_PACKED_CAPTURE_OK = 0,
    MBOX2_PACKED_CAPTURE_NOT_READY = 1,
    MBOX2_PACKED_CAPTURE_FULL = 2,
    MBOX2_PACKED_CAPTURE_STALE_GENERATION = 3,
    MBOX2_PACKED_CAPTURE_INVALID = 4,
    MBOX2_PACKED_CAPTURE_COUNTER_EXHAUSTED = 5,
    MBOX2_PACKED_CAPTURE_UNDERRUN = 6
} Mbox2PackedCaptureResult;

static inline bool
Mbox2PackedCaptureCapacityIsValid(uint32_t capacity) {
    return capacity >= 2 && (capacity & (capacity - 1)) == 0;
}

/* Initialise only while both producers and the consumer are quiesced. */
static inline bool
Mbox2PackedCapturePairInit(Mbox2PackedCapturePairState *pair,
                           Mbox2PackedCaptureRingState *interface4,
                           Mbox2PackedCaptureRingState *interface5,
                           uint32_t capacity,
                           uint64_t generation) {
    if (!pair || !interface4 || !interface5 || interface4 == interface5 ||
        !Mbox2PackedCaptureCapacityIsValid(capacity) ||
        !Mbox2PackedCaptureRingAtomicsAreLockFree()) {
        return false;
    }

    pair->capacity_frames = capacity;
    pair->reserved = 0;
    __atomic_store_n(&pair->generation, generation, __ATOMIC_RELAXED);
    __atomic_store_n(&pair->read_frame, UINT64_C(0), __ATOMIC_RELAXED);
    __atomic_store_n(&interface4->write_frame, UINT64_C(0), __ATOMIC_RELAXED);
    __atomic_store_n(&interface4->overrun_events, UINT64_C(0), __ATOMIC_RELAXED);
    __atomic_store_n(&interface4->underrun_events, UINT64_C(0), __ATOMIC_RELAXED);
    __atomic_store_n(&interface5->write_frame, UINT64_C(0), __ATOMIC_RELAXED);
    __atomic_store_n(&interface5->overrun_events, UINT64_C(0), __ATOMIC_RELAXED);
    __atomic_store_n(&interface5->underrun_events, UINT64_C(0), __ATOMIC_RELAXED);
    return true;
}

static inline Mbox2PackedCaptureResult
Mbox2PackedCaptureRingPush(Mbox2PackedCapturePairState *pair,
                           Mbox2PackedCaptureRingState *ring,
                           Mbox2PackedS24StereoFrame *slots,
                           const Mbox2PackedS24StereoFrame *frame,
                           uint64_t expected_generation) {
    if (!pair || !ring || !slots || !frame ||
        !Mbox2PackedCaptureCapacityIsValid(pair->capacity_frames)) {
        return MBOX2_PACKED_CAPTURE_INVALID;
    }
    if (__atomic_load_n(&pair->generation, __ATOMIC_ACQUIRE) !=
        expected_generation) {
        return MBOX2_PACKED_CAPTURE_STALE_GENERATION;
    }

    const uint64_t write =
        __atomic_load_n(&ring->write_frame, __ATOMIC_RELAXED);
    const uint64_t read =
        __atomic_load_n(&pair->read_frame, __ATOMIC_ACQUIRE);
    if (write < read) {
        return MBOX2_PACKED_CAPTURE_COUNTER_EXHAUSTED;
    }

    const uint64_t used = write - read;
    if (used > pair->capacity_frames) {
        return MBOX2_PACKED_CAPTURE_INVALID;
    }
    if (used == pair->capacity_frames) {
        __atomic_fetch_add(&ring->overrun_events, UINT64_C(1),
                           __ATOMIC_RELAXED);
        return MBOX2_PACKED_CAPTURE_FULL;
    }
    if (write == UINT64_MAX) {
        return MBOX2_PACKED_CAPTURE_COUNTER_EXHAUSTED;
    }

    slots[write & (pair->capacity_frames - 1)] = *frame;
    __atomic_store_n(&ring->write_frame, write + 1, __ATOMIC_RELEASE);
    return MBOX2_PACKED_CAPTURE_OK;
}

/*
 * Ingest one completed AdaptiveRead isochronous packet. actual_bytes may be
 * shorter than the expected packed-S24 payload; missing bytes are zero-filled
 * to the expected sample-frame count and UNDERRUN is returned. The packet is
 * committed atomically as a whole, so a full ring never receives a partial
 * packet and cannot silently lose sample-time alignment.
 */
static inline Mbox2PackedCaptureResult
Mbox2PackedCaptureRingPushIsochPacket(
    Mbox2PackedCapturePairState *pair,
    Mbox2PackedCaptureRingState *ring,
    Mbox2PackedS24StereoFrame *slots,
    const uint8_t *packetBytes,
    uint16_t actualBytes,
    uint16_t expectedSampleFrames,
    uint64_t expectedGeneration) {
    if (!pair || !ring || !slots ||
        (!packetBytes && actualBytes != 0) ||
        !Mbox2PackedCaptureCapacityIsValid(pair->capacity_frames) ||
        expectedSampleFrames == 0 ||
        expectedSampleFrames >
            MBOX2_CAPTURE_MAX_SAMPLE_FRAMES_PER_USB_PACKET) {
        return MBOX2_PACKED_CAPTURE_INVALID;
    }

    const uint32_t expectedBytes =
        (uint32_t)expectedSampleFrames *
        MBOX2_PACKED_S24_STEREO_FRAME_BYTES;
    if (actualBytes > expectedBytes) {
        return MBOX2_PACKED_CAPTURE_INVALID;
    }
    if (__atomic_load_n(&pair->generation, __ATOMIC_ACQUIRE) !=
        expectedGeneration) {
        return MBOX2_PACKED_CAPTURE_STALE_GENERATION;
    }

    const uint64_t write =
        __atomic_load_n(&ring->write_frame, __ATOMIC_RELAXED);
    const uint64_t read =
        __atomic_load_n(&pair->read_frame, __ATOMIC_ACQUIRE);
    if (write < read) {
        return MBOX2_PACKED_CAPTURE_COUNTER_EXHAUSTED;
    }
    const uint64_t used = write - read;
    if (used > pair->capacity_frames) {
        return MBOX2_PACKED_CAPTURE_INVALID;
    }
    if (expectedSampleFrames > pair->capacity_frames - used) {
        __atomic_fetch_add(&ring->overrun_events, UINT64_C(1),
                           __ATOMIC_RELAXED);
        return MBOX2_PACKED_CAPTURE_FULL;
    }
    if (write > UINT64_MAX - expectedSampleFrames) {
        return MBOX2_PACKED_CAPTURE_COUNTER_EXHAUSTED;
    }

    const uint32_t mask = pair->capacity_frames - 1;
    for (uint16_t i = 0; i < expectedSampleFrames; ++i) {
        Mbox2PackedS24StereoFrame frame = {0};
        const uint32_t byteOffset =
            (uint32_t)i * MBOX2_PACKED_S24_STEREO_FRAME_BYTES;
        uint32_t available = 0;
        if (actualBytes > byteOffset) {
            available = actualBytes - byteOffset;
            if (available > MBOX2_PACKED_S24_STEREO_FRAME_BYTES) {
                available = MBOX2_PACKED_S24_STEREO_FRAME_BYTES;
            }
        }
        if (available != 0) {
            memcpy(frame.bytes, packetBytes + byteOffset, available);
        }
        slots[(write + i) & mask] = frame;
    }

    __atomic_store_n(&ring->write_frame,
                     write + expectedSampleFrames, __ATOMIC_RELEASE);
    if (actualBytes < expectedBytes) {
        __atomic_fetch_add(&ring->underrun_events, UINT64_C(1),
                           __ATOMIC_RELAXED);
        return MBOX2_PACKED_CAPTURE_UNDERRUN;
    }
    return MBOX2_PACKED_CAPTURE_OK;
}

static inline Mbox2PackedCaptureResult
Mbox2PackedCapturePairReadyFrames(
    const Mbox2PackedCapturePairState *pair,
    const Mbox2PackedCaptureRingState *interface4,
    const Mbox2PackedCaptureRingState *interface5,
    uint64_t expected_generation,
    uint64_t *ready_frames) {
    if (!pair || !interface4 || !interface5 || interface4 == interface5 ||
        !ready_frames ||
        !Mbox2PackedCaptureCapacityIsValid(pair->capacity_frames)) {
        return MBOX2_PACKED_CAPTURE_INVALID;
    }
    if (__atomic_load_n(&pair->generation, __ATOMIC_ACQUIRE) !=
        expected_generation) {
        return MBOX2_PACKED_CAPTURE_STALE_GENERATION;
    }

    const uint64_t read =
        __atomic_load_n(&pair->read_frame, __ATOMIC_ACQUIRE);
    const uint64_t write4 =
        __atomic_load_n(&interface4->write_frame, __ATOMIC_ACQUIRE);
    const uint64_t write5 =
        __atomic_load_n(&interface5->write_frame, __ATOMIC_ACQUIRE);
    if (write4 < read || write5 < read) {
        return MBOX2_PACKED_CAPTURE_COUNTER_EXHAUSTED;
    }

    const uint64_t available4 = write4 - read;
    const uint64_t available5 = write5 - read;
    if (available4 > pair->capacity_frames ||
        available5 > pair->capacity_frames) {
        return MBOX2_PACKED_CAPTURE_INVALID;
    }

    *ready_frames = available4 < available5 ? available4 : available5;
    return MBOX2_PACKED_CAPTURE_OK;
}

/*
 * Consume a common sample-frame range from both capture rings. The caller
 * chooses frame_count no greater than PairReadyFrames(). The single shared
 * read cursor advances only after both channel pairs have been copied.
 */
static inline Mbox2PackedCaptureResult
Mbox2PackedCapturePairRead(
    Mbox2PackedCapturePairState *pair,
    Mbox2PackedCaptureRingState *interface4,
    const Mbox2PackedS24StereoFrame *slots4,
    Mbox2PackedCaptureRingState *interface5,
    const Mbox2PackedS24StereoFrame *slots5,
    Mbox2PackedS24QuadFrame *output,
    uint32_t frame_count,
    uint64_t expected_generation) {
    if (!pair || !interface4 || !slots4 || !interface5 || !slots5 ||
        interface4 == interface5 || slots4 == slots5 ||
        (!output && frame_count != 0)) {
        return MBOX2_PACKED_CAPTURE_INVALID;
    }

    uint64_t ready = 0;
    const Mbox2PackedCaptureResult status =
        Mbox2PackedCapturePairReadyFrames(
            pair, interface4, interface5, expected_generation, &ready);
    if (status != MBOX2_PACKED_CAPTURE_OK) {
        return status;
    }
    if (frame_count > ready) {
        return MBOX2_PACKED_CAPTURE_NOT_READY;
    }
    if (frame_count == 0) {
        return MBOX2_PACKED_CAPTURE_OK;
    }

    const uint64_t read =
        __atomic_load_n(&pair->read_frame, __ATOMIC_RELAXED);
    if (frame_count > UINT64_MAX - read) {
        return MBOX2_PACKED_CAPTURE_COUNTER_EXHAUSTED;
    }

    const uint32_t mask = pair->capacity_frames - 1;
    for (uint32_t i = 0; i < frame_count; ++i) {
        const uint64_t sample_frame = read + i;
        const Mbox2PackedS24StereoFrame *a = &slots4[sample_frame & mask];
        const Mbox2PackedS24StereoFrame *b = &slots5[sample_frame & mask];
        memcpy(&output[i].bytes[0], a->bytes,
               MBOX2_PACKED_S24_STEREO_FRAME_BYTES);
        memcpy(&output[i].bytes[MBOX2_PACKED_S24_STEREO_FRAME_BYTES],
               b->bytes, MBOX2_PACKED_S24_STEREO_FRAME_BYTES);
    }

    __atomic_store_n(&pair->read_frame, read + frame_count, __ATOMIC_RELEASE);
    return MBOX2_PACKED_CAPTURE_OK;
}
