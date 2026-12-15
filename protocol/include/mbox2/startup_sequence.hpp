#pragma once

#include <cstdint>

namespace mbox2::startup {

// A side-effect-free model of the ordering recovered from the original
// Mavericks initHardware() path. This does not issue USB requests or open
// interfaces. The host must report success from ordinary, non-seizing USB
// operations before submitting each event.

enum class Stage : std::uint8_t {
    awaitingConfiguration,
    awaitingInterface0,
    awaitingInterface6,
    awaitingFirmwareHandshake,
    readyForAudioEngineCreation,
    failed,
};

enum class Event : std::uint8_t {
    configurationReady,
    interface0Rematched,
    interface6Rematched,
    firmwareHandshakeAccepted,
    operationFailed,
};

struct Sequence {
    Stage stage{Stage::awaitingConfiguration};

    constexpr bool terminal() const noexcept {
        return stage == Stage::readyForAudioEngineCreation ||
               stage == Stage::failed;
    }

    // Returns true only when the event is valid for the current stage.
    // Invalid/out-of-order events leave the state unchanged.
    constexpr bool advance(Event event) noexcept {
        if (stage == Stage::failed ||
            stage == Stage::readyForAudioEngineCreation) {
            return false;
        }

        if (event == Event::operationFailed) {
            stage = Stage::failed;
            return true;
        }

        switch (stage) {
            case Stage::awaitingConfiguration:
                if (event != Event::configurationReady) return false;
                stage = Stage::awaitingInterface0;
                return true;
            case Stage::awaitingInterface0:
                if (event != Event::interface0Rematched) return false;
                stage = Stage::awaitingInterface6;
                return true;
            case Stage::awaitingInterface6:
                if (event != Event::interface6Rematched) return false;
                stage = Stage::awaitingFirmwareHandshake;
                return true;
            case Stage::awaitingFirmwareHandshake:
                if (event != Event::firmwareHandshakeAccepted) return false;
                stage = Stage::readyForAudioEngineCreation;
                return true;
            case Stage::readyForAudioEngineCreation:
            case Stage::failed:
                return false;
        }
        return false;
    }
};

} // namespace mbox2::startup
