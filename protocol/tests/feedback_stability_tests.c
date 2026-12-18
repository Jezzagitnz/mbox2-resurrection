#include "mbox2/feedback_stability.h"

#include <assert.h>
#include <stdint.h>

static Mbox2FeedbackRate rate(uint32_t whole, uint32_t fraction) {
    Mbox2FeedbackRate value = {whole, fraction};
    return value;
}

int main(void) {
    assert(Mbox2FeedbackStabilityWindow(2) == 128);
    assert(Mbox2FeedbackStabilityWindow(4) == 64);
    assert(Mbox2FeedbackStabilityWindow(1) == 256);
    assert(Mbox2FeedbackStabilityWindow(0) == 64);

    Mbox2FeedbackMode mode;
    assert(Mbox2FeedbackModeFromCallbackResult(
        MBOX2_FEEDBACK_IOReturn_SUCCESS, UINT32_C(0x00300000), &mode));
    assert(mode == MBOX2_FEEDBACK_MODE_CLOSEST_VALID_RATE);
    assert(Mbox2FeedbackModeFromCallbackResult(
        MBOX2_FEEDBACK_IOReturn_NO_BANDWIDTH, UINT32_C(0x00300000), &mode));
    assert(mode == MBOX2_FEEDBACK_MODE_NO_BANDWIDTH_WITH_FEEDBACK);
    assert(Mbox2FeedbackModeFromCallbackResult(
        MBOX2_FEEDBACK_IOReturn_NO_BANDWIDTH, 0, &mode));
    assert(mode == MBOX2_FEEDBACK_MODE_NO_BANDWIDTH_WITHOUT_FEEDBACK);
    assert(!Mbox2FeedbackModeFromCallbackResult(1, 0, &mode));

    // Mirrors the original bandwidth check using the caller's packet cap.
    assert(Mbox2FeedbackSampleRateFitsPacket(48000, 0, 6, 294));
    assert(Mbox2FeedbackSampleRateFitsPacket(44100, 0, 6, 294));
    assert(Mbox2FeedbackSampleRateFitsPacket(49166, 0, 6, 294));
    assert(!Mbox2FeedbackSampleRateFitsPacket(49167, 0, 6, 294));
    assert(!Mbox2FeedbackSampleRateFitsPacket(49333, 0, 6, 294));
    assert(!Mbox2FeedbackSampleRateFitsPacket(50000, 0, 6, 294));
    assert(!Mbox2FeedbackSampleRateFitsPacket(1000, 0, 6, 294));
    assert(!Mbox2FeedbackSampleRateFitsPacket(48000, 0, 6, 293));

    Mbox2FeedbackStabilityState state;
    assert(Mbox2FeedbackStabilityInit(
        &state, 2, rate(48000, 0),
        MBOX2_FEEDBACK_MODE_CLOSEST_VALID_RATE));
    assert(state.stabilityWindow == 128);

    // A one-off rate candidate cannot change the published sample rate.
    Mbox2FeedbackStabilityResult result =
        Mbox2FeedbackStabilityObserve(
            &state, rate(44100, 0),
            MBOX2_FEEDBACK_MODE_CLOSEST_VALID_RATE);
    assert(!result.changed && state.rateRemaining == 128);

    // A return to the published rate cancels the pending candidate.
    result = Mbox2FeedbackStabilityObserve(
        &state, rate(48000, 0),
        MBOX2_FEEDBACK_MODE_CLOSEST_VALID_RATE);
    assert(!result.changed && !state.hasRateCandidate);

    // A changed candidate restarts its own countdown. First observation loads
    // 128; the next 128 matching observations complete the window.
    result = Mbox2FeedbackStabilityObserve(
        &state, rate(44100, 0),
        MBOX2_FEEDBACK_MODE_CLOSEST_VALID_RATE);
    assert(!result.changed && state.rateRemaining == 128);
    for (unsigned int i = 0; i < 127; ++i) {
        result = Mbox2FeedbackStabilityObserve(
            &state, rate(44100, 0),
            MBOX2_FEEDBACK_MODE_CLOSEST_VALID_RATE);
        assert(!result.changed);
    }
    assert(state.rateRemaining == 1);
    result = Mbox2FeedbackStabilityObserve(
        &state, rate(44100, 0),
        MBOX2_FEEDBACK_MODE_CLOSEST_VALID_RATE);
    assert(result.changed && result.rateChanged && !result.modeChanged);
    assert(result.rate.whole == 44100);
    assert(state.publishedRate.whole == 44100);

    // Mode-only changes use a separate, equally sized stability countdown.
    for (unsigned int i = 0; i < 128; ++i) {
        result = Mbox2FeedbackStabilityObserve(
            &state, rate(44100, 0),
            MBOX2_FEEDBACK_MODE_NO_BANDWIDTH_WITH_FEEDBACK);
        assert(!result.changed);
    }
    result = Mbox2FeedbackStabilityObserve(
        &state, rate(44100, 0),
        MBOX2_FEEDBACK_MODE_NO_BANDWIDTH_WITH_FEEDBACK);
    assert(result.changed && !result.rateChanged && result.modeChanged);
    assert(result.mode == MBOX2_FEEDBACK_MODE_NO_BANDWIDTH_WITH_FEEDBACK);

    // A rate and mode change arriving together is published as one event once
    // either independent candidate track reaches its stability threshold.
    result = Mbox2FeedbackStabilityObserve(
        &state, rate(48000, 25),
        MBOX2_FEEDBACK_MODE_NO_BANDWIDTH_WITHOUT_FEEDBACK);
    assert(!result.changed);
    for (unsigned int i = 0; i < 128; ++i) {
        result = Mbox2FeedbackStabilityObserve(
            &state, rate(48000, 25),
            MBOX2_FEEDBACK_MODE_NO_BANDWIDTH_WITHOUT_FEEDBACK);
    }
    assert(result.changed && result.rateChanged && result.modeChanged);
    assert(result.rate.whole == 48000 && result.rate.fraction == 25);
    assert(result.mode == MBOX2_FEEDBACK_MODE_NO_BANDWIDTH_WITHOUT_FEEDBACK);

    return 0;
}
