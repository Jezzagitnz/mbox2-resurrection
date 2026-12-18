#pragma once

#include <cstdint>

namespace mbox2::engine {

/*
 * Pure engine lifecycle model. It contains no process, USB or CoreAudio calls.
 *
 * STARTING becomes RUNNING only after the selected backend confirms readiness.
 * STOPPING becomes STOPPED only after in-flight work is drained. FAULTED never
 * restarts automatically; recovery is an explicit, separately authorised
 * transition through STOPPING.
 */

enum class State : std::uint8_t {
    stopped,
    starting,
    running,
    stopping,
    faulted,
};

enum class Event : std::uint8_t {
    startRequested,
    backendReady,
    startupFailedCleanly,
    cleanupFailed,
    stopRequested,
    transfersDrained,
    runtimeFailure,
    drainFailed,
    explicitRecoveryRequested,
};

struct Lifecycle {
    State state{State::stopped};

    constexpr bool terminal() const noexcept {
        return state == State::faulted;
    }

    constexpr bool advance(Event event) noexcept {
        switch (state) {
            case State::stopped:
                if (event != Event::startRequested) return false;
                state = State::starting;
                return true;

            case State::starting:
                switch (event) {
                    case Event::backendReady:
                        state = State::running;
                        return true;
                    case Event::startupFailedCleanly:
                        state = State::stopped;
                        return true;
                    case Event::cleanupFailed:
                        state = State::faulted;
                        return true;
                    default:
                        return false;
                }

            case State::running:
                if (event == Event::stopRequested) {
                    state = State::stopping;
                    return true;
                }
                if (event == Event::runtimeFailure) {
                    state = State::faulted;
                    return true;
                }
                return false;

            case State::stopping:
                if (event == Event::transfersDrained) {
                    state = State::stopped;
                    return true;
                }
                if (event == Event::drainFailed) {
                    state = State::faulted;
                    return true;
                }
                return false;

            case State::faulted:
                if (event != Event::explicitRecoveryRequested) return false;
                state = State::stopping;
                return true;
        }
        return false;
    }
};

} // namespace mbox2::engine
