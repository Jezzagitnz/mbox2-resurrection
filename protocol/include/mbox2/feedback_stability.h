#pragma once

/*
 * Host-independent model of the original AsyncFeedback candidate stability
 * logic. The caller supplies the candidate IOAudioSampleRate pair returned by
 * GetClosestValidSampleRate and the mode selected from its IOReturn.
 *
 * The original window is 0x100 / feedbackFrequency, where the original getter
 * reads endpoint bRefresh and defaults to 4. The Mbox 2 descriptor has
 * bRefresh=2, giving 128 observations. Rate and mode have independent
 * countdowns; either becoming stable publishes the current pair together.
 */

#include <stdbool.h>
#include <stdint.h>

#define MBOX2_FEEDBACK_IOReturn_SUCCESS INT32_C(0)
#define MBOX2_FEEDBACK_IOReturn_NO_BANDWIDTH UINT32_C(0xe00002ec)

typedef struct Mbox2FeedbackRate {
    uint32_t whole;
    uint32_t fraction;
} Mbox2FeedbackRate;

typedef enum Mbox2FeedbackMode {
    MBOX2_FEEDBACK_MODE_CLOSEST_VALID_RATE = 2,
    MBOX2_FEEDBACK_MODE_NO_BANDWIDTH_WITH_FEEDBACK = 3,
    MBOX2_FEEDBACK_MODE_NO_BANDWIDTH_WITHOUT_FEEDBACK = 4
} Mbox2FeedbackMode;

typedef struct Mbox2FeedbackStabilityState {
    uint16_t stabilityWindow;
    bool hasPublishedRate;
    Mbox2FeedbackRate publishedRate;
    Mbox2FeedbackMode publishedMode;
    bool hasRateCandidate;
    Mbox2FeedbackRate rateCandidate;
    uint16_t rateRemaining;
    bool hasModeCandidate;
    Mbox2FeedbackMode modeCandidate;
    uint16_t modeRemaining;
} Mbox2FeedbackStabilityState;

typedef struct Mbox2FeedbackStabilityResult {
    bool changed;
    bool rateChanged;
    bool modeChanged;
    Mbox2FeedbackRate rate;
    Mbox2FeedbackMode mode;
} Mbox2FeedbackStabilityResult;

static inline bool
Mbox2FeedbackRateEqual(Mbox2FeedbackRate a, Mbox2FeedbackRate b) {
    return a.whole == b.whole && a.fraction == b.fraction;
}

static inline uint16_t
Mbox2FeedbackStabilityWindow(uint8_t feedbackFrequency) {
    const uint16_t frequency = feedbackFrequency ? feedbackFrequency : 4;
    return (uint16_t)(UINT16_C(0x100) / frequency);
}

/* Mirrors the original FeedbackIsValidSampleRate bandwidth gate.
 * The rate pair is kept as the two integer fields supplied by the original
 * IOAudioSampleRate callback; the original code adds them before this test.
 */
static inline bool
Mbox2FeedbackSampleRateFitsPacket(uint32_t rateWhole,
                                 uint32_t rateFraction,
                                 uint16_t bytesPerSampleFrame,
                                 uint16_t maximumPacketBytes) {
    const uint64_t rate = (uint64_t)rateWhole + rateFraction;
    if (rate <= 1'000 || bytesPerSampleFrame == 0) {
        return false;
    }
    const uint64_t bytesPerUsbFrame =
        (rate * bytesPerSampleFrame) / 1'000;
    return bytesPerUsbFrame <= maximumPacketBytes;
}

static inline bool
Mbox2FeedbackModeFromCallbackResult(uint32_t iorReturn,
                                    uint32_t feedbackQ16,
                                    Mbox2FeedbackMode *mode) {
    if (!mode) {
        return false;
    }
    if (iorReturn == MBOX2_FEEDBACK_IOReturn_SUCCESS) {
        *mode = MBOX2_FEEDBACK_MODE_CLOSEST_VALID_RATE;
        return true;
    }
    if (iorReturn == MBOX2_FEEDBACK_IOReturn_NO_BANDWIDTH) {
        *mode = feedbackQ16
            ? MBOX2_FEEDBACK_MODE_NO_BANDWIDTH_WITH_FEEDBACK
            : MBOX2_FEEDBACK_MODE_NO_BANDWIDTH_WITHOUT_FEEDBACK;
        return true;
    }
    return false;
}

static inline bool
Mbox2FeedbackStabilityInit(Mbox2FeedbackStabilityState *state,
                           uint8_t feedbackFrequency,
                           Mbox2FeedbackRate initialRate,
                           Mbox2FeedbackMode initialMode) {
    if (!state ||
        (initialMode != MBOX2_FEEDBACK_MODE_CLOSEST_VALID_RATE &&
         initialMode != MBOX2_FEEDBACK_MODE_NO_BANDWIDTH_WITH_FEEDBACK &&
         initialMode != MBOX2_FEEDBACK_MODE_NO_BANDWIDTH_WITHOUT_FEEDBACK)) {
        return false;
    }

    *state = (Mbox2FeedbackStabilityState){0};
    state->stabilityWindow =
        Mbox2FeedbackStabilityWindow(feedbackFrequency);
    if (state->stabilityWindow == 0) {
        return false;
    }
    state->hasPublishedRate = true;
    state->publishedRate = initialRate;
    state->publishedMode = initialMode;
    return true;
}

static inline Mbox2FeedbackStabilityResult
Mbox2FeedbackStabilityObserve(Mbox2FeedbackStabilityState *state,
                              Mbox2FeedbackRate candidateRate,
                              Mbox2FeedbackMode candidateMode) {
    Mbox2FeedbackStabilityResult result = {0};
    if (!state || !state->hasPublishedRate || state->stabilityWindow == 0 ||
        (candidateMode != MBOX2_FEEDBACK_MODE_CLOSEST_VALID_RATE &&
         candidateMode != MBOX2_FEEDBACK_MODE_NO_BANDWIDTH_WITH_FEEDBACK &&
         candidateMode != MBOX2_FEEDBACK_MODE_NO_BANDWIDTH_WITHOUT_FEEDBACK)) {
        return result;
    }

    const bool rateDiffers =
        !Mbox2FeedbackRateEqual(candidateRate, state->publishedRate);
    const bool modeDiffers = candidateMode != state->publishedMode;
    bool rateBecameStable = false;
    bool modeBecameStable = false;

    if (!rateDiffers) {
        state->hasRateCandidate = false;
        state->rateRemaining = 0;
    } else if (!state->hasRateCandidate ||
               !Mbox2FeedbackRateEqual(candidateRate, state->rateCandidate)) {
        state->hasRateCandidate = true;
        state->rateCandidate = candidateRate;
        state->rateRemaining = state->stabilityWindow;
    } else if (state->rateRemaining > 0) {
        --state->rateRemaining;
        rateBecameStable = state->rateRemaining == 0;
    }

    if (!modeDiffers) {
        state->hasModeCandidate = false;
        state->modeRemaining = 0;
    } else if (!state->hasModeCandidate ||
               candidateMode != state->modeCandidate) {
        state->hasModeCandidate = true;
        state->modeCandidate = candidateMode;
        state->modeRemaining = state->stabilityWindow;
    } else if (state->modeRemaining > 0) {
        --state->modeRemaining;
        modeBecameStable = state->modeRemaining == 0;
    }

    if (rateBecameStable || modeBecameStable) {
        result.changed = true;
        result.rateChanged = rateDiffers;
        result.modeChanged = modeDiffers;
        result.rate = candidateRate;
        result.mode = candidateMode;

        state->publishedRate = candidateRate;
        state->publishedMode = candidateMode;
        state->hasRateCandidate = false;
        state->rateRemaining = 0;
        state->hasModeCandidate = false;
        state->modeRemaining = 0;
    }
    return result;
}
