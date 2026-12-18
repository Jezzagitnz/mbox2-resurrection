#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace mbox2::audio {

/*
 * Bounded, host-independent pairing model for the two independent Mbox 2
 * stereo capture endpoints:
 *   interface 4 -> input channels 1/2 (analogue pair)
 *   interface 5 -> input channels 3/4 (S/PDIF pair)
 *
 * The caller supplies decoded, sign-extended 24-bit samples and the absolute
 * sample time assigned from the validated USB-frame/sample-clock model.
 *
 * This model never combines samples with different timestamps and never
 * silently discards an unmatched frame. If the earliest queued timestamps
 * disagree, pop() reports desynchronisation; the engine must stop or apply a
 * separately reviewed recovery policy. Queue capacity is fixed at compile
 * time; there is no allocation or blocking.
 */

constexpr std::int32_t kS24Minimum = -8'388'608;
constexpr std::int32_t kS24Maximum =  8'388'607;

enum class CaptureSubmitResult : std::uint8_t {
    accepted,
    invalidInterface,
    invalidSample,
    duplicateSampleTime,
    staleSampleTime,
    queueFull,
};

enum class CapturePairResult : std::uint8_t {
    waiting,
    paired,
    desynchronised,
};

struct StereoCaptureSample {
    std::uint64_t sampleTime{0};
    std::int32_t left{0};
    std::int32_t right{0};
};

struct FourChannelCaptureSample {
    std::uint64_t sampleTime{0};
    std::array<std::int32_t, 4> channels{};
};

struct CapturePairStatus {
    CapturePairResult result{CapturePairResult::waiting};
    std::uint64_t interface4SampleTime{0};
    std::uint64_t interface5SampleTime{0};
};

template <std::size_t Capacity>
class CapturePairSynchronizer {
    static_assert(Capacity > 0, "capture staging capacity must be nonzero");

    struct Slot {
        bool occupied{false};
        StereoCaptureSample sample{};
    };

public:
    CaptureSubmitResult submit(std::uint8_t interfaceNumber,
                               const StereoCaptureSample& sample) noexcept {
        if (interfaceNumber != 4 && interfaceNumber != 5) {
            return CaptureSubmitResult::invalidInterface;
        }
        if (sample.left < kS24Minimum || sample.left > kS24Maximum ||
            sample.right < kS24Minimum || sample.right > kS24Maximum) {
            return CaptureSubmitResult::invalidSample;
        }
        if (hasPublished_ && sample.sampleTime <= lastPublishedSampleTime_) {
            return CaptureSubmitResult::staleSampleTime;
        }

        auto& queue = interfaceNumber == 4 ? interface4_ : interface5_;
        for (const auto& slot : queue) {
            if (slot.occupied && slot.sample.sampleTime == sample.sampleTime) {
                return CaptureSubmitResult::duplicateSampleTime;
            }
        }
        for (auto& slot : queue) {
            if (!slot.occupied) {
                slot.sample = sample;
                slot.occupied = true;
                return CaptureSubmitResult::accepted;
            }
        }
        return CaptureSubmitResult::queueFull;
    }

    CapturePairStatus pop(FourChannelCaptureSample& output) noexcept {
        const Slot* left = earliest(interface4_);
        const Slot* right = earliest(interface5_);
        if (left == nullptr || right == nullptr) {
            return {CapturePairResult::waiting,
                    left ? left->sample.sampleTime : 0,
                    right ? right->sample.sampleTime : 0};
        }
        if (left->sample.sampleTime != right->sample.sampleTime) {
            return {CapturePairResult::desynchronised,
                    left->sample.sampleTime,
                    right->sample.sampleTime};
        }

        const std::uint64_t sampleTime = left->sample.sampleTime;
        output.sampleTime = sampleTime;
        output.channels = {
            left->sample.left,
            left->sample.right,
            right->sample.left,
            right->sample.right
        };
        erase(interface4_, sampleTime);
        erase(interface5_, sampleTime);
        lastPublishedSampleTime_ = sampleTime;
        hasPublished_ = true;
        return {CapturePairResult::paired, sampleTime, sampleTime};
    }

    void reset() noexcept {
        for (auto& slot : interface4_) slot.occupied = false;
        for (auto& slot : interface5_) slot.occupied = false;
        lastPublishedSampleTime_ = 0;
        hasPublished_ = false;
    }

    std::size_t pendingInterface4() const noexcept {
        return count(interface4_);
    }

    std::size_t pendingInterface5() const noexcept {
        return count(interface5_);
    }

private:
    template <typename Queue>
    static const Slot* earliest(const Queue& queue) noexcept {
        const Slot* result = nullptr;
        for (const auto& slot : queue) {
            if (slot.occupied &&
                (result == nullptr ||
                 slot.sample.sampleTime < result->sample.sampleTime)) {
                result = &slot;
            }
        }
        return result;
    }

    template <typename Queue>
    static void erase(Queue& queue, std::uint64_t sampleTime) noexcept {
        for (auto& slot : queue) {
            if (slot.occupied && slot.sample.sampleTime == sampleTime) {
                slot.occupied = false;
                return;
            }
        }
    }

    template <typename Queue>
    static std::size_t count(const Queue& queue) noexcept {
        std::size_t result = 0;
        for (const auto& slot : queue) {
            if (slot.occupied) ++result;
        }
        return result;
    }

    std::array<Slot, Capacity> interface4_{};
    std::array<Slot, Capacity> interface5_{};
    std::uint64_t lastPublishedSampleTime_{0};
    bool hasPublished_{false};
};

} // namespace mbox2::audio
