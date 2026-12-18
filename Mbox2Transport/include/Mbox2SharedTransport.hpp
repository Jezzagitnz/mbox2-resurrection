#pragma once
/*
 * Mbox 2 shared audio transport ABI prototype.
 * Software-only: no IOKit, CoreAudio, or USB calls.
 */
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>

#if !defined(__clang__) && !defined(__GNUC__)
#error "This prototype requires Clang/GCC __atomic builtins"
#endif

namespace mbox2_transport {

constexpr uint32_t kMagic = 0x3242584d; // "MXB2" in little-endian memory
constexpr uint32_t kAbiMajor = 1;
constexpr uint32_t kAbiMinor = 0;
constexpr uint32_t kSampleRate = 48000; // initial software-test rate only
constexpr uint32_t kCaptureChannels = 4;
constexpr uint32_t kPlaybackChannels = 2;
constexpr uint32_t kBytesPerSample = 3; // packed signed 24-bit little-endian
constexpr uint32_t kCaptureFrameBytes = kCaptureChannels * kBytesPerSample;
constexpr uint32_t kPlaybackFrameBytes = kPlaybackChannels * kBytesPerSample;
constexpr uint32_t kRingFrames = 32768;
constexpr uint32_t kRingMask = kRingFrames - 1;

static_assert((kRingFrames & (kRingFrames - 1)) == 0, "ring size must be a power of two");
static_assert(__atomic_always_lock_free(8, nullptr), "64-bit atomics must be lock-free");

struct alignas(64) CaptureSlot {
    uint64_t words[2]; // 12 useful bytes; remaining four bytes are padding
};

struct alignas(64) PlaybackSlot {
    uint64_t sample_time_plus_one; // zero means invalid/unpublished
    uint64_t packed_stereo;        // six useful bytes; remaining two are padding
};

struct alignas(64) CaptureRing {
    uint64_t write_index;
    uint64_t read_index;
    uint64_t overrun_count;
    uint64_t underrun_count;
    CaptureSlot slots[kRingFrames];
};

struct alignas(64) PlaybackRing {
    uint64_t write_count;
    uint64_t miss_count;
    PlaybackSlot slots[kRingFrames];
};

struct alignas(64) SharedTransport {
    uint32_t magic;
    uint32_t abi_major;
    uint32_t abi_minor;
    uint32_t struct_bytes;
    uint32_t sample_rate;
    uint32_t capture_channels;
    uint32_t playback_channels;
    uint32_t sample_bytes;
    uint64_t generation;
    CaptureRing capture;
    PlaybackRing playback;
};

inline void initialise(SharedTransport *t, uint64_t generation) {
    std::memset(t, 0, sizeof(*t));
    t->magic = kMagic;
    t->abi_major = kAbiMajor;
    t->abi_minor = kAbiMinor;
    t->struct_bytes = static_cast<uint32_t>(sizeof(*t));
    t->sample_rate = kSampleRate;
    t->capture_channels = kCaptureChannels;
    t->playback_channels = kPlaybackChannels;
    t->sample_bytes = kBytesPerSample;
    t->generation = generation;
}

inline bool validate(const SharedTransport *t, size_t mapped_bytes) {
    return t && mapped_bytes >= sizeof(*t) &&
        t->magic == kMagic && t->abi_major == kAbiMajor &&
        t->struct_bytes == sizeof(*t) &&
        t->sample_rate == kSampleRate &&
        t->capture_channels == kCaptureChannels &&
        t->playback_channels == kPlaybackChannels &&
        t->sample_bytes == kBytesPerSample;
}

// Single producer (USB engine), single consumer (HAL). On full, drop the
// incoming frame and count it; never overwrite unread capture data.
inline bool capture_push(SharedTransport *t, const uint8_t frame[kCaptureFrameBytes]) {
    auto *r = &t->capture;
    const uint64_t w = __atomic_load_n(&r->write_index, __ATOMIC_RELAXED);
    const uint64_t rd = __atomic_load_n(&r->read_index, __ATOMIC_ACQUIRE);
    if (w - rd >= kRingFrames) {
        __atomic_add_fetch(&r->overrun_count, 1, __ATOMIC_RELAXED);
        return false;
    }
    uint64_t words[2] = {};
    std::memcpy(words, frame, kCaptureFrameBytes);
    auto *slot = &r->slots[w & kRingMask];
    __atomic_store_n(&slot->words[0], words[0], __ATOMIC_RELAXED);
    __atomic_store_n(&slot->words[1], words[1], __ATOMIC_RELAXED);
    __atomic_store_n(&r->write_index, w + 1, __ATOMIC_RELEASE);
    return true;
}

inline bool capture_pop(SharedTransport *t, uint8_t frame[kCaptureFrameBytes]) {
    auto *r = &t->capture;
    const uint64_t rd = __atomic_load_n(&r->read_index, __ATOMIC_RELAXED);
    const uint64_t w = __atomic_load_n(&r->write_index, __ATOMIC_ACQUIRE);
    if (rd == w) {
        __atomic_add_fetch(&r->underrun_count, 1, __ATOMIC_RELAXED);
        return false;
    }
    auto *slot = &r->slots[rd & kRingMask];
    uint64_t words[2] = {
        __atomic_load_n(&slot->words[0], __ATOMIC_RELAXED),
        __atomic_load_n(&slot->words[1], __ATOMIC_RELAXED)
    };
    std::memcpy(frame, words, kCaptureFrameBytes);
    __atomic_store_n(&r->read_index, rd + 1, __ATOMIC_RELEASE);
    return true;
}

// HAL writer stores one already-mixed stereo frame at its Core Audio sample
// time. A zero tag invalidates a slot while it is being replaced.
inline bool playback_write_at(SharedTransport *t, uint64_t sample_time,
                              const uint8_t frame[kPlaybackFrameBytes]) {
    if (sample_time == std::numeric_limits<uint64_t>::max()) return false;
    auto *r = &t->playback;
    auto *slot = &r->slots[sample_time & kRingMask];
    uint64_t packed = 0;
    std::memcpy(&packed, frame, kPlaybackFrameBytes);
    __atomic_store_n(&slot->sample_time_plus_one, uint64_t{0}, __ATOMIC_RELEASE);
    __atomic_store_n(&slot->packed_stereo, packed, __ATOMIC_RELAXED);
    __atomic_store_n(&slot->sample_time_plus_one, sample_time + 1, __ATOMIC_RELEASE);
    __atomic_add_fetch(&r->write_count, 1, __ATOMIC_RELAXED);
    return true;
}

// USB engine reads by hardware sample time. Missing/overwritten frames return
// false so the caller can emit silence and increment its own device counter.
inline bool playback_read_at(const SharedTransport *t, uint64_t sample_time,
                             uint8_t frame[kPlaybackFrameBytes]) {
    if (sample_time == std::numeric_limits<uint64_t>::max()) return false;
    const auto *slot = &t->playback.slots[sample_time & kRingMask];
    const uint64_t expected = sample_time + 1;
    const uint64_t before = __atomic_load_n(&slot->sample_time_plus_one, __ATOMIC_ACQUIRE);
    if (before != expected) return false;
    const uint64_t packed = __atomic_load_n(&slot->packed_stereo, __ATOMIC_RELAXED);
    const uint64_t after = __atomic_load_n(&slot->sample_time_plus_one, __ATOMIC_ACQUIRE);
    if (after != expected) return false;
    std::memcpy(frame, &packed, kPlaybackFrameBytes);
    return true;
}

} // namespace mbox2_transport
