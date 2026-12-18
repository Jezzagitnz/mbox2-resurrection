#pragma once

/*
 * Host-independent health contract for the Mbox 2 user-space USB engine.
 *
 * Events are applied on one serialized engine/control thread. USB completion
 * callbacks should enqueue compact results; do not call this from the HAL
 * real-time DoIOOperation path. Stream publication is tracked separately
 * from successful transfers and advancing hardware sample time.
 */

#include "mbox2/engine_boot_sequence.hpp"
#include "mbox2/feedback_10_14.h"

#include <cstdint>

namespace mbox2::engine {

enum class HandshakePollState : std::uint8_t {
    notAttempted,
    retrying,
    exitedOnNonRetryResponse,
    retryLimitReached,
    requestFailed,
};

enum class EngineFault : std::uint8_t {
    none,
    deviceOwnershipConflict,
    deviceOpenFailed,
    interfaceOwnershipConflict,
    interfaceOpenFailed,
    profileConfigurationFailed,
    playbackTransferFailed,
    captureTransferFailed,
    captureOverrun,
    sampleTimeWentBackwards,
};

struct EngineHealthSnapshot {
    bool deviceDetected{false};
    bool deviceOpened{false};
    HandshakePollState handshake{HandshakePollState::notAttempted};
    bool playbackInterface2Open{false};
    bool captureInterface4Open{false};
    bool captureInterface5Open{false};
    bool profileConfigured{false};
    bool streamsPublished{false};

    std::uint64_t validFeedbackPackets{0};
    std::uint64_t invalidFeedbackPackets{0};
    std::uint64_t playbackCompletions{0};
    std::uint64_t captureInterface4Frames{0};
    std::uint64_t captureInterface5Frames{0};
    std::uint64_t hardwareSampleTime{0};
    std::uint64_t sampleTimeAdvances{0};
    bool hasHardwareSampleTime{false};

    std::uint32_t latestFeedbackQ16{0};
    EngineFault fault{EngineFault::none};

    constexpr bool interfacesOpen() const noexcept {
        return playbackInterface2Open &&
               captureInterface4Open &&
               captureInterface5Open;
    }

    constexpr bool transfersActive() const noexcept {
        return validFeedbackPackets != 0 &&
               playbackCompletions != 0 &&
               captureInterface4Frames != 0 &&
               captureInterface5Frames != 0;
    }

    constexpr bool audioHealthy() const noexcept {
        return fault == EngineFault::none &&
               deviceDetected &&
               deviceOpened &&
               handshake == HandshakePollState::exitedOnNonRetryResponse &&
               interfacesOpen() &&
               profileConfigured &&
               transfersActive() &&
               sampleTimeAdvances != 0;
    }
};

class EngineHealth {
public:
    void noteDeviceDetected() noexcept {
        state_.deviceDetected = true;
    }

    void noteDeviceOpen(startup::InterfaceOpenResult result) noexcept {
        if (result == startup::InterfaceOpenResult::opened) {
            state_.deviceOpened = true;
            return;
        }
        state_.fault = result == startup::InterfaceOpenResult::exclusiveAccess
            ? EngineFault::deviceOwnershipConflict
            : EngineFault::deviceOpenFailed;
    }

    void noteHandshakeTransfer(bool requestSucceeded,
                               std::uint32_t transferred,
                               std::uint8_t response,
                               bool retryLimitReached = false) noexcept {
        if (!requestSucceeded || transferred != 1) {
            state_.handshake = HandshakePollState::requestFailed;
            return;
        }
        if (response == 1) {
            state_.handshake = retryLimitReached
                ? HandshakePollState::retryLimitReached
                : HandshakePollState::retrying;
            return;
        }
        state_.handshake = HandshakePollState::exitedOnNonRetryResponse;
    }

    void noteInterfaceOpen(std::uint8_t interfaceNumber,
                           startup::InterfaceOpenResult result) noexcept {
        if (result != startup::InterfaceOpenResult::opened) {
            state_.fault =
                result == startup::InterfaceOpenResult::exclusiveAccess
                    ? EngineFault::interfaceOwnershipConflict
                    : EngineFault::interfaceOpenFailed;
            return;
        }

        switch (interfaceNumber) {
            case 2: state_.playbackInterface2Open = true; break;
            case 4: state_.captureInterface4Open = true; break;
            case 5: state_.captureInterface5Open = true; break;
            default: state_.fault = EngineFault::interfaceOpenFailed; break;
        }
    }

    void noteProfileConfiguration(bool succeeded) noexcept {
        if (succeeded) {
            state_.profileConfigured = true;
        } else {
            state_.fault = EngineFault::profileConfigurationFailed;
        }
    }

    void noteFeedbackPacket(bool transferSucceeded,
                            const std::uint8_t *bytes,
                            std::uint32_t actualLength) noexcept {
        if (!transferSucceeded || !bytes || actualLength != 3) {
            ++state_.invalidFeedbackPackets;
            return;
        }

        const std::uint32_t q16 = Mbox2Feedback10_14ToQ16(bytes);
        if (!Mbox2FeedbackQ16IsSupportedRate(q16)) {
            ++state_.invalidFeedbackPackets;
            return;
        }

        state_.latestFeedbackQ16 = q16;
        ++state_.validFeedbackPackets;
    }

    void notePlaybackCompletion(bool succeeded) noexcept {
        if (succeeded) {
            ++state_.playbackCompletions;
        } else {
            state_.fault = EngineFault::playbackTransferFailed;
        }
    }

    void noteCaptureFrames(std::uint8_t interfaceNumber,
                           std::uint64_t frames,
                           bool succeeded) noexcept {
        if (!succeeded) {
            state_.fault = EngineFault::captureTransferFailed;
            return;
        }

        switch (interfaceNumber) {
            case 4: state_.captureInterface4Frames += frames; break;
            case 5: state_.captureInterface5Frames += frames; break;
            default: state_.fault = EngineFault::captureTransferFailed; break;
        }
    }

    void noteCaptureOverrun() noexcept {
        state_.fault = EngineFault::captureOverrun;
    }

    void noteStreamsPublished() noexcept {
        state_.streamsPublished = true;
    }

    void noteHardwareSampleTime(std::uint64_t sampleTime) noexcept {
        if (!state_.hasHardwareSampleTime) {
            state_.hardwareSampleTime = sampleTime;
            state_.hasHardwareSampleTime = true;
            return;
        }
        if (sampleTime < state_.hardwareSampleTime) {
            state_.fault = EngineFault::sampleTimeWentBackwards;
            return;
        }
        if (sampleTime > state_.hardwareSampleTime) {
            ++state_.sampleTimeAdvances;
        }
        state_.hardwareSampleTime = sampleTime;
    }

    EngineHealthSnapshot snapshot() const noexcept {
        return state_;
    }

private:
    EngineHealthSnapshot state_{};
};

} // namespace mbox2::engine
