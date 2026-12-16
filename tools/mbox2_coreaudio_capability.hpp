#pragma once

#include <cstddef>

namespace mbox2::coreaudio {

struct CapabilitySnapshot {
    bool deviceFound{false};
    unsigned inputChannels{0};
    unsigned outputChannels{0};
    unsigned inputStreams{0};
    unsigned outputStreams{0};
    unsigned inputFormats{0};
    unsigned outputFormats{0};
};

enum class BackendVerdict {
    DeviceNotFound,
    NoUsableStreams,
    IncompleteDuplex,
    MissingFormats,
    CandidateForIOProcTest
};

inline BackendVerdict classify(const CapabilitySnapshot &s) {
    if (!s.deviceFound) return BackendVerdict::DeviceNotFound;
    const bool hasInput = s.inputChannels > 0 && s.inputStreams > 0;
    const bool hasOutput = s.outputChannels > 0 && s.outputStreams > 0;
    if (!hasInput && !hasOutput) return BackendVerdict::NoUsableStreams;
    if (!hasInput || !hasOutput) return BackendVerdict::IncompleteDuplex;
    if (s.inputFormats == 0 || s.outputFormats == 0)
        return BackendVerdict::MissingFormats;
    return BackendVerdict::CandidateForIOProcTest;
}

inline const char *verdictName(BackendVerdict v) {
    switch (v) {
        case BackendVerdict::DeviceNotFound: return "DEVICE_NOT_FOUND";
        case BackendVerdict::NoUsableStreams: return "NO_USABLE_STREAMS";
        case BackendVerdict::IncompleteDuplex: return "INCOMPLETE_DUPLEX";
        case BackendVerdict::MissingFormats: return "MISSING_FORMATS";
        case BackendVerdict::CandidateForIOProcTest: return "CANDIDATE_FOR_IOPROC_TEST";
    }
    return "UNKNOWN";
}

} // namespace mbox2::coreaudio
