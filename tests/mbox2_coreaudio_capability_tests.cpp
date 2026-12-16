#include "mbox2_coreaudio_capability.hpp"

#include <cassert>
#include <cstdio>

using namespace mbox2::coreaudio;

int main() {
    assert(classify({false, 2, 2, 1, 1, 1, 1}) == BackendVerdict::DeviceNotFound);
    assert(classify({true, 0, 0, 0, 0, 0, 0}) == BackendVerdict::NoUsableStreams);
    assert(classify({true, 2, 0, 1, 0, 1, 0}) == BackendVerdict::IncompleteDuplex);
    assert(classify({true, 2, 2, 1, 1, 1, 0}) == BackendVerdict::MissingFormats);
    assert(classify({true, 4, 2, 2, 1, 2, 1}) == BackendVerdict::CandidateForIOProcTest);
    // Channels without stream objects are not sufficient evidence of a usable backend.
    assert(classify({true, 2, 2, 0, 0, 1, 1}) == BackendVerdict::NoUsableStreams);
    std::puts("Core Audio capability classifier: 6 tests passed");
    return 0;
}
