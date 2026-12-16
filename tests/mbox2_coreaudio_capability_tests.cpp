#include "mbox2_coreaudio_capability.hpp"

#include <cassert>
#include <cstdio>

using namespace mbox2::coreaudio;

int main() {
    assert(classify({false, 4, 2, 2, 1, 2, 1, true, true, true, true}) ==
           BackendVerdict::DeviceNotFound);
    assert(classify({true, 0, 0, 0, 0, 0, 0}) == BackendVerdict::NoUsableStreams);
    assert(classify({true, 4, 0, 2, 0, 2, 0}) == BackendVerdict::IncompleteDuplex);
    assert(classify({true, 4, 2, 2, 1, 2, 0}) == BackendVerdict::MissingFormats);
    assert(classify({true, 4, 2, 2, 1, 2, 1, true, true, true, true}) ==
           BackendVerdict::CandidateForIOProcTest);
    assert(classify({true, 2, 2, 0, 0, 1, 1}) == BackendVerdict::NoUsableStreams);
    assert(classify({true, 2, 2, 2, 1, 2, 1, true, true, true, true}) ==
           BackendVerdict::IncompleteTopology);
    assert(classify({true, 4, 1, 2, 1, 2, 1, true, true, true, true}) ==
           BackendVerdict::IncompleteTopology);
    assert(classify({true, 6, 2, 2, 1, 2, 1, true, true, true, true}) ==
           BackendVerdict::IncompleteTopology);
    assert(classify({true, 4, 2, 2, 1, 2, 1, true, false, false, true}) ==
           BackendVerdict::NoCommonSupportedSampleRate);
    assert(classify({true, 4, 2, 2, 1, 2, 1, true, false, true, false}) ==
           BackendVerdict::CandidateForIOProcTest);
    assert(classify({true, 4, 2, 2, 1, 2, 1, false, true, false, true}) ==
           BackendVerdict::CandidateForIOProcTest);

    constexpr auto uid = "AppleUSBAudioEngine:Digidesign:Mbox 2:123456:2,4,5";
    assert(isMbox2USBDevice(true, "Mbox 2", uid));
    assert(isMbox2USBDevice(true, "DIGIDESIGN MBOX 2", uid));
    assert(!isMbox2USBDevice(false, "Mbox 2", uid));
    assert(!isMbox2USBDevice(true, "Mbox 2 Mini", uid));
    assert(!isMbox2USBDevice(true, "Mbox 2", "USB:Digidesign:Mbox 2:123:2,4"));
    assert(!isMbox2USBDevice(true, "Mbox 2", "AppleUSBAudioEngine:Avid:Mbox 2:123:2,4"));
    assert(!isMbox2USBDevice(true, "Avid Audio Interface", uid));
    std::puts("Core Audio capability and identity tests: 19 tests passed");
    return 0;
}
