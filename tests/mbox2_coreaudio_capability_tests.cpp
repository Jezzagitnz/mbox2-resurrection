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

    // Identity gate: reject generic vendor names, other Mbox models and non-USB devices.
    assert(isMbox2USBDevice(true, "Digidesign Mbox 2"));
    assert(isMbox2USBDevice(true, "DIGIDESIGN MBOX 2"));
    assert(!isMbox2USBDevice(false, "Digidesign Mbox 2"));
    assert(!isMbox2USBDevice(true, "Digidesign Mbox Mini"));
    assert(!isMbox2USBDevice(true, "Avid Audio Interface"));
    std::puts("Core Audio capability and identity tests: 11 tests passed");
    return 0;
}
