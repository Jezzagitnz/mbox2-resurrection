#include "mbox2/backend_policy.hpp"

#include <cassert>

using namespace mbox2::backend;

int main() {
    NativeAudioProfile profile{};
    assert(evaluateNativeAudio(profile) == NativeAudioDecision::waitForDevice);

    profile.devicePresent = true;
    assert(evaluateNativeAudio(profile) == NativeAudioDecision::waitForStreams);

    profile.inputStreamsPresent = true;
    profile.outputStreamsPresent = true;
    profile.inputChannels = 2;
    profile.outputChannels = 2;
    profile.bitsPerChannel = 24;
    profile.packed = true;
    profile.signedInteger = true;
    profile.sampleRateAvailable = true;
    assert(evaluateNativeAudio(profile) == NativeAudioDecision::blockedTopology);

    profile.inputChannels = 4;
    profile.bitsPerChannel = 16;
    assert(evaluateNativeAudio(profile) == NativeAudioDecision::blockedFormat);

    profile.bitsPerChannel = 24;
    profile.packed = false;
    assert(evaluateNativeAudio(profile) == NativeAudioDecision::blockedFormat);

    profile.packed = true;
    profile.signedInteger = false;
    assert(evaluateNativeAudio(profile) == NativeAudioDecision::blockedFormat);

    profile.signedInteger = true;
    profile.sampleRateAvailable = false;
    assert(evaluateNativeAudio(profile) == NativeAudioDecision::blockedSampleRate);

    profile.sampleRateAvailable = true;
    assert(evaluateNativeAudio(profile) == NativeAudioDecision::useAppleCoreAudio);
    return 0;
}
