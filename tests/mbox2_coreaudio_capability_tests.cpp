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

    // Require the exact Apple USB Audio UID identity, not just a matching display name.
    constexpr auto uid = "AppleUSBAudioEngine:Digidesign:Mbox 2:123456:2,4,5";
    assert(isMbox2USBDevice(true, "Mbox 2", uid));
    assert(isMbox2USBDevice(true, "DIGIDESIGN MBOX 2", uid));
    assert(!isMbox2USBDevice(false, "Mbox 2", uid));
    assert(!isMbox2USBDevice(true, "Mbox 2 Mini", uid));
    assert(!isMbox2USBDevice(true, "Mbox 2", "USB:Digidesign:Mbox 2:123:2,4"));
    assert(!isMbox2USBDevice(true, "Mbox 2", "AppleUSBAudioEngine:Avid:Mbox 2:123:2,4"));
    assert(!isMbox2USBDevice(true, "Avid Audio Interface", uid));
    std::puts("Core Audio capability and identity tests: 13 tests passed");
    return 0;
}
