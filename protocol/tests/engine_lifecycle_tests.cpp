#include "mbox2/engine_lifecycle.hpp"

#include <cassert>

using namespace mbox2::engine;

int main() {
    Lifecycle lifecycle;
    assert(lifecycle.state == State::stopped);

    assert(!lifecycle.advance(Event::backendReady));
    assert(lifecycle.advance(Event::startRequested));
    assert(lifecycle.state == State::starting);
    assert(!lifecycle.advance(Event::stopRequested));

    assert(lifecycle.advance(Event::backendReady));
    assert(lifecycle.state == State::running);
    assert(!lifecycle.advance(Event::startRequested));

    assert(lifecycle.advance(Event::stopRequested));
    assert(lifecycle.state == State::stopping);
    assert(!lifecycle.advance(Event::startRequested));

    assert(lifecycle.advance(Event::transfersDrained));
    assert(lifecycle.state == State::stopped);

    assert(lifecycle.advance(Event::startRequested));
    assert(lifecycle.advance(Event::cleanupFailed));
    assert(lifecycle.state == State::faulted);
    assert(lifecycle.terminal());
    assert(!lifecycle.advance(Event::startRequested));
    assert(!lifecycle.advance(Event::backendReady));

    // Recovery is explicit and still requires a confirmed drain.
    assert(lifecycle.advance(Event::explicitRecoveryRequested));
    assert(lifecycle.state == State::stopping);
    assert(lifecycle.advance(Event::transfersDrained));
    assert(lifecycle.state == State::stopped);
    assert(!lifecycle.terminal());
    return 0;
}
