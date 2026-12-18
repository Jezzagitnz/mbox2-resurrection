#pragma once

#include <cstdint>

namespace mbox2::backend {

/*
 * No-dext backend gate.
 *
 * This policy deliberately has no direct-USB fallback. Under the current
 * product constraints, a custom USB audio engine cannot take over interfaces
 * owned by Apple's USB Audio class driver, and the dext/seize/service-eviction
 * routes are excluded. The only accepted audio route is a genuinely usable
 * CoreAudio device supplied by Apple's class driver.
 */

enum class NativeAudioDecision : std::uint8_t {
    waitForDevice,
    waitForStreams,
    blockedTopology,
    blockedFormat,
    blockedSampleRate,
    useAppleCoreAudio,
};

struct NativeAudioProfile {
    bool devicePresent{false};
    bool inputStreamsPresent{false};
    bool outputStreamsPresent{false};
    std::uint8_t inputChannels{0};
    std::uint8_t outputChannels{0};
    std::uint8_t bitsPerChannel{0};
    bool packed{false};
    bool signedInteger{false};
    bool sampleRateAvailable{false};
};

constexpr NativeAudioDecision evaluateNativeAudio(
    const NativeAudioProfile& profile) noexcept {
    if (!profile.devicePresent) {
        return NativeAudioDecision::waitForDevice;
    }
    if (!profile.inputStreamsPresent || !profile.outputStreamsPresent) {
        return NativeAudioDecision::waitForStreams;
    }
    if (profile.inputChannels != 4 || profile.outputChannels != 2) {
        return NativeAudioDecision::blockedTopology;
    }
    if (profile.bitsPerChannel != 24 || !profile.packed ||
        !profile.signedInteger) {
        return NativeAudioDecision::blockedFormat;
    }
    if (!profile.sampleRateAvailable) {
        return NativeAudioDecision::blockedSampleRate;
    }
    return NativeAudioDecision::useAppleCoreAudio;
}

} // namespace mbox2::backend
