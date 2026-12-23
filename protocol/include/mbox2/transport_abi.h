#pragma once

/*
 * Stable, pointer-free shared-memory ABI for the Mbox 2 engine/HAL boundary.
 *
 * This header defines layout only. It performs no mapping, USB I/O, Core Audio
 * calls, allocation, or device initialisation. All offsets are relative to the
 * beginning of one shared-memory mapping.
 */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MBOX2_TRANSPORT_MAGIC UINT32_C(0x3242584D) /* "MXB2" little-endian */
#define MBOX2_TRANSPORT_ABI_VERSION UINT16_C(2)
#define MBOX2_TRANSPORT_MAX_CAPTURE_CHANNELS UINT16_C(4)
#define MBOX2_TRANSPORT_MAX_PLAYBACK_CHANNELS UINT16_C(2)
#define MBOX2_TRANSPORT_DEFAULT_RING_CAPACITY_FRAMES UINT32_C(256)

typedef struct Mbox2TransportRegion {
    uint32_t magic;
    uint16_t abi_version;
    uint16_t header_bytes;
    uint32_t region_bytes;
    uint32_t flags;

    /* Incremented whenever the engine stops/restarts or changes stream format. */
    uint64_t generation;

    uint32_t sample_rate;
    uint16_t active_capture_channels;
    uint16_t active_playback_channels;

    uint32_t capture_capacity_frames;
    uint32_t playback_capacity_frames;

    /* Monotonic frame counters; never wrap intentionally within a generation. */
    uint64_t capture_write_frame;
    uint64_t capture_read_frame;

    /* Absolute sample frame corresponding to the host-time anchor below. */
    uint64_t hardware_sample_time;

    /*
     * Coherent hardware-clock snapshot. The engine publishes these fields under
     * hardware_clock_sequence; readers accept only matching even sequence values.
     * hardware_host_time uses the host's absolute-time tick domain.
     */
    uint64_t hardware_clock_sequence;
    uint64_t hardware_clock_generation;
    uint64_t hardware_host_time;

    /* Byte offsets from mapping base; zero means that ring is not configured. */
    uint32_t capture_ring_offset;
    uint32_t playback_ring_offset;

    /* Relaxed atomic event counters; not clocks or synchronization primitives. */
    uint64_t capture_overrun_events;
    uint64_t capture_underrun_events;
    uint64_t playback_missing_events;
    uint64_t playback_stale_generation_events;
} Mbox2TransportRegion;

typedef struct Mbox2CaptureFrame {
    float samples[MBOX2_TRANSPORT_MAX_CAPTURE_CHANNELS];
} Mbox2CaptureFrame;

typedef struct Mbox2PlaybackFrame {
    uint64_t sample_time;
    float samples[MBOX2_TRANSPORT_MAX_PLAYBACK_CHANNELS];
} Mbox2PlaybackFrame;

#ifdef __cplusplus
} /* extern "C" */

#include <atomic>
#include <type_traits>

static_assert(std::is_standard_layout<Mbox2TransportRegion>::value,
              "Transport header must have standard layout");
static_assert(std::is_trivially_copyable<Mbox2TransportRegion>::value,
              "Transport header must be trivially copyable");
static_assert(alignof(Mbox2TransportRegion) >= alignof(uint64_t),
              "64-bit counters must be naturally aligned");
static_assert(offsetof(Mbox2TransportRegion, generation) == 16,
              "Unexpected generation offset");
static_assert(offsetof(Mbox2TransportRegion, capture_write_frame) == 40,
              "Unexpected capture counter offset");
static_assert(offsetof(Mbox2TransportRegion, hardware_sample_time) == 56,
              "Unexpected hardware sample-time offset");
static_assert(offsetof(Mbox2TransportRegion, hardware_clock_sequence) == 64,
              "Unexpected hardware clock sequence offset");
static_assert(offsetof(Mbox2TransportRegion, hardware_clock_generation) == 72,
              "Unexpected hardware clock generation offset");
static_assert(offsetof(Mbox2TransportRegion, hardware_host_time) == 80,
              "Unexpected hardware host-time offset");
static_assert(sizeof(Mbox2TransportRegion) == 128,
              "Transport header size changed; bump ABI version");
static_assert(sizeof(Mbox2CaptureFrame) == sizeof(float) * 4,
              "Capture frame layout changed");
static_assert(sizeof(Mbox2PlaybackFrame) == sizeof(uint64_t) + sizeof(float) * 2,
              "Playback frame layout changed");

/*
 * Shared counters are plain fixed-width integers in the C ABI. Access them
 * only through acquire/release atomics; never read/write them non-atomically
 * once the mapping is shared between processes.
 */
inline uint64_t Mbox2AtomicLoadAcquire(const uint64_t* value) noexcept {
    return __atomic_load_n(value, __ATOMIC_ACQUIRE);
}

inline void Mbox2AtomicStoreRelease(uint64_t* value, uint64_t next) noexcept {
    __atomic_store_n(value, next, __ATOMIC_RELEASE);
}

inline bool Mbox2TransportAtomicsAreLockFree() noexcept {
    alignas(8) uint64_t probe = 0;
    return __atomic_is_lock_free(sizeof(probe), &probe);
}
#else
static inline uint64_t Mbox2AtomicLoadAcquire(const uint64_t* value) {
    return __atomic_load_n(value, __ATOMIC_ACQUIRE);
}

static inline void Mbox2AtomicStoreRelease(uint64_t* value, uint64_t next) {
    __atomic_store_n(value, next, __ATOMIC_RELEASE);
}

static inline int Mbox2TransportAtomicsAreLockFree(void) {
    _Alignas(8) uint64_t probe = 0;
    return __atomic_is_lock_free(sizeof(probe), &probe);
}
#endif
