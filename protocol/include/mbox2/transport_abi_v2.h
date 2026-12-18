#pragma once

/*
 * Mbox 2 packed-24 shared-memory ABI v2.
 *
 * This is a software-only layout contract. It contains no IOKit, CoreAudio,
 * USB, mapping or allocation calls. Audio samples remain packed 24-bit
 * integers in USB wire byte order (big-endian); no float conversion occurs.
 */
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MBOX2_TRANSPORT24_MAGIC UINT32_C(0x3242584D) /* "MXB2" little-endian */
#define MBOX2_TRANSPORT24_ABI_VERSION UINT16_C(2)
#define MBOX2_TRANSPORT24_CAPTURE_CHANNELS UINT16_C(4)
#define MBOX2_TRANSPORT24_PLAYBACK_CHANNELS UINT16_C(2)
#define MBOX2_TRANSPORT24_BYTES_PER_SAMPLE UINT8_C(3)
#define MBOX2_TRANSPORT24_BYTE_ORDER_BIG UINT8_C(1)

typedef struct Mbox2Transport24Region {
    uint32_t magic;
    uint16_t abi_version;
    uint16_t header_bytes;
    uint32_t region_bytes;
    uint32_t flags;
    uint64_t generation;

    uint32_t sample_rate;
    uint16_t capture_channels;
    uint16_t playback_channels;
    uint8_t bytes_per_sample;
    uint8_t byte_order;
    uint16_t reserved_format;

    uint32_t capture_capacity_frames;
    uint32_t playback_capacity_frames;
    uint32_t reserved_alignment;

    uint64_t capture_write_frame;
    uint64_t capture_read_frame;
    uint64_t hardware_sample_time;

    uint32_t capture_ring_offset;
    uint32_t playback_ring_offset;

    uint64_t capture_overrun_events;
    uint64_t capture_underrun_events;
    uint64_t playback_missing_events;
    uint64_t playback_stale_generation_events;
} Mbox2Transport24Region;

typedef struct Mbox2Packed24CaptureFrame {
    uint8_t bytes[12]; /* 4 channels x 3 bytes, big-endian signed PCM */
} Mbox2Packed24CaptureFrame;

typedef struct Mbox2Packed24PlaybackFrame {
    uint64_t sample_time;
    uint8_t bytes[6]; /* 2 channels x 3 bytes, big-endian signed PCM */
    uint8_t reserved[2];
} Mbox2Packed24PlaybackFrame;

#ifdef __cplusplus
} /* extern "C" */

#include <atomic>
#include <type_traits>

static_assert(std::is_standard_layout<Mbox2Transport24Region>::value,
              "Transport24 header must have standard layout");
static_assert(std::is_trivially_copyable<Mbox2Transport24Region>::value,
              "Transport24 header must be trivially copyable");
static_assert(offsetof(Mbox2Transport24Region, generation) == 16,
              "Unexpected Transport24 generation offset");
static_assert(offsetof(Mbox2Transport24Region, capture_write_frame) == 48,
              "Unexpected Transport24 capture counter offset");
static_assert(offsetof(Mbox2Transport24Region, hardware_sample_time) == 64,
              "Unexpected Transport24 hardware clock offset");
static_assert(sizeof(Mbox2Transport24Region) == 112,
              "Transport24 header size changed; bump ABI version");
static_assert(sizeof(Mbox2Packed24CaptureFrame) == 12,
              "Packed 24-bit capture frame must be 12 bytes");
static_assert(sizeof(Mbox2Packed24PlaybackFrame) == 16,
              "Packed 24-bit playback frame must be 16 bytes");

inline bool Mbox2Transport24AtomicsAreLockFree() noexcept {
    alignas(8) uint64_t probe = 0;
    return __atomic_is_lock_free(sizeof(probe), &probe);
}
#endif
