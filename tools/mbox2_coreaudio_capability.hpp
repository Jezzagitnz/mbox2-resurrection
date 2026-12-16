#pragma once

#include <cstddef>
#include <cctype>
#include <string_view>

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

// Require both the exact Mbox 2 model name and USB transport. A generic
// "Digidesign", "Avid", or "Mbox" substring is not sufficient identity.
inline bool isMbox2USBDevice(bool usbTransport, std::string_view name) {
    if (!usbTransport) return false;
    constexpr std::string_view target = "mbox 2";
    for (std::size_t i = 0; i + target.size() <= name.size(); ++i) {
        bool match = true;
        for (std::size_t j = 0; j < target.size(); ++j) {
            const auto ch = static_cast<unsigned char>(name[i + j]);
            if (static_cast<char>(std::tolower(ch)) != target[j]) {
                match = false;
                break;
            }
        }
        if (match) return true;
    }
    return false;
}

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
