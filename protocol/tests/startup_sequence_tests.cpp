#include "mbox2/startup_sequence.hpp"

#include <cassert>

using mbox2::startup::Event;
using mbox2::startup::Sequence;
using mbox2::startup::Stage;

int main() {
    Sequence sequence{};
    assert(sequence.stage == Stage::awaitingConfiguration);
    assert(!sequence.terminal());

    // Later steps cannot be skipped or reordered.
    assert(!sequence.advance(Event::interface0Rematched));
    assert(sequence.stage == Stage::awaitingConfiguration);

    assert(sequence.advance(Event::configurationReady));
    assert(sequence.stage == Stage::awaitingInterface0);
    assert(sequence.advance(Event::interface0Rematched));
    assert(sequence.stage == Stage::awaitingInterface6);
    assert(sequence.advance(Event::interface6Rematched));
    assert(sequence.stage == Stage::awaitingFirmwareHandshake);

    // Audio-engine creation is gated on an explicitly accepted handshake.
    assert(!sequence.advance(Event::configurationReady));
    assert(sequence.stage == Stage::awaitingFirmwareHandshake);
    assert(sequence.advance(Event::firmwareHandshakeAccepted));
    assert(sequence.stage == Stage::readyForAudioEngineCreation);
    assert(sequence.terminal());
    assert(!sequence.advance(Event::operationFailed));

    // Any reported operation failure is terminal; no implicit retry/reset.
    Sequence failed{};
    assert(failed.advance(Event::operationFailed));
    assert(failed.stage == Stage::failed);
    assert(failed.terminal());
    assert(!failed.advance(Event::configurationReady));

    return 0;
}
