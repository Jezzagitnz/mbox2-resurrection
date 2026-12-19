#include "mbox2/engine_health.hpp"

#include <cassert>
#include <cstdint>

using namespace mbox2::engine;
using mbox2::startup::InterfaceOpenResult;

int main() {
    EngineHealth health;

    // Publishing streams alone is deliberately not a healthy audio engine.
    health.noteStreamsPublished();
    auto state = health.snapshot();
    assert(state.streamsPublished);
    assert(!state.audioHealthy());

    health.noteDeviceDetected();
    health.noteDeviceOpen(InterfaceOpenResult::opened);

    // Response 1 means retry, not ready. A retry-limit exit is not healthy.
    health.noteHandshakeTransfer(true, 1, 1, false);
    assert(health.snapshot().handshake == HandshakePollState::retrying);
    health.noteHandshakeTransfer(true, 1, 1, true);
    assert(health.snapshot().handshake == HandshakePollState::retryLimitReached);
    assert(!health.snapshot().audioHealthy());

    // A non-retry response only exits polling; transfers must still prove life.
    health.noteHandshakeTransfer(true, 1, 0);
    health.noteInterfaceOpen(2, InterfaceOpenResult::opened);
    health.noteInterfaceOpen(4, InterfaceOpenResult::opened);
    health.noteInterfaceOpen(5, InterfaceOpenResult::opened);
    health.noteProfileConfiguration(true);

    const std::uint8_t feedback48k[3] = {0x00, 0x00, 0x0C};
    health.noteFeedbackPacket(true, feedback48k, 3);
    health.notePlaybackCompletion(true);
    health.noteCaptureFrames(4, 48, true);
    assert(!health.snapshot().audioHealthy()); // Pair B has not advanced.
    health.noteCaptureFrames(5, 48, true);
    assert(!health.snapshot().audioHealthy()); // Sample time has not advanced.
    health.noteHardwareSampleTime(512);
    assert(!health.snapshot().audioHealthy()); // First timestamp is not progression.
    health.noteHardwareSampleTime(1024);
    assert(health.snapshot().audioHealthy());

    // Bad feedback is counted but does not erase the last valid feedback.
    health.noteFeedbackPacket(true, feedback48k, 2);
    state = health.snapshot();
    assert(state.validFeedbackPackets == 1);
    assert(state.invalidFeedbackPackets == 1);
    assert(state.latestFeedbackQ16 == 0x00300000);
    assert(state.audioHealthy());

    // An exclusive interface owner is a hard stop; no seize fallback exists.
    EngineHealth conflict;
    conflict.noteDeviceDetected();
    conflict.noteDeviceOpen(InterfaceOpenResult::opened);
    conflict.noteInterfaceOpen(4, InterfaceOpenResult::exclusiveAccess);
    assert(conflict.snapshot().fault == EngineFault::interfaceOwnershipConflict);
    assert(!conflict.snapshot().audioHealthy());

    // A later sample-time regression is an explicit health failure.
    health.noteHardwareSampleTime(511);
    assert(health.snapshot().fault == EngineFault::sampleTimeWentBackwards);
    assert(!health.snapshot().audioHealthy());

    return 0;
}
