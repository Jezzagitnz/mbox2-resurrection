#include "mbox2/startup_sequence.hpp"

#include <cassert>

using mbox2::startup::Event;
using mbox2::startup::Sequence;
using mbox2::startup::Stage;

int main() {
    Sequence sequence{};
    assert(sequence.stage == Stage::awaitingConfiguration);
    assert(!sequence.terminal());

    assert(!sequence.advance(Event::interface0Rematched));
    assert(sequence.stage == Stage::awaitingConfiguration);

    assert(sequence.advance(Event::configurationReady));
    assert(sequence.stage == Stage::awaitingInterface0);
    assert(sequence.advance(Event::interface0Rematched));
    assert(sequence.stage == Stage::awaitingInterface6);
    assert(sequence.advance(Event::interface6Rematched));
    assert(sequence.stage == Stage::awaitingFirmwareHandshakeReturn);

    // The handshake helper returns void. The event means only that its
    // polling loop returned, not that response 0x01 was accepted.
    assert(!sequence.advance(Event::configurationReady));
    assert(sequence.stage == Stage::awaitingFirmwareHandshakeReturn);
    assert(sequence.advance(Event::firmwareHandshakeReturned));
    assert(sequence.stage == Stage::readyForAudioEngineCreation);
    assert(sequence.terminal());
    assert(!sequence.advance(Event::operationFailed));

    Sequence failed{};
    assert(failed.advance(Event::operationFailed));
    assert(failed.stage == Stage::failed);
    assert(failed.terminal());
    assert(!failed.advance(Event::configurationReady));

    return 0;
}
