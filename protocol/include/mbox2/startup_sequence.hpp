#pragma once

#include <cstdint>

namespace mbox2::startup {

// A side-effect-free model of the ordering recovered from the original
// Mavericks initHardware() path. This does not issue USB requests or open
// interfaces. The host must report completion of ordinary, non-seizing
// operations before submitting each event.
//
// Important: FirmwareHandshake() returns void. Its 0x01 response is a retry
// condition, not an acceptance signal. This model records only that the
// polling routine returned; it does not claim firmware acceptance or proven
// hardware initialisation.
enum class Stage : std::uint8_t {
    awaitingConfiguration,
    awaitingInterface0,
    awaitingInterface6,
    awaitingFirmwareHandshakeReturn,
    readyForAudioEngineCreation,
    failed,
};

enum class Event : std::uint8_t {
    configurationReady,
    interface0Rematched,
    interface6Rematched,
    firmwareHandshakeReturned,
    operationFailed,
};

struct Sequence {
    Stage stage{Stage::awaitingConfiguration};

    constexpr bool terminal() const noexcept {
        return stage == Stage::readyForAudioEngineCreation ||
               stage == Stage::failed;
    }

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
                stage = Stage::awaitingFirmwareHandshakeReturn;
                return true;
            case Stage::awaitingFirmwareHandshakeReturn:
                if (event != Event::firmwareHandshakeReturned) return false;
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
