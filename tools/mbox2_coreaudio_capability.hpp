#pragma once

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

inline bool equalIgnoringCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const auto ac = static_cast<unsigned char>(a[i]);
        const auto bc = static_cast<unsigned char>(b[i]);
        if (std::tolower(ac) != std::tolower(bc)) return false;
    }
    return true;
}

// Identify the physical Mbox 2 published by Apple's USB Audio class driver.
// TN3190 documents the AppleUSBAudioEngine UID prefix as:
// AppleUSBAudioEngine:<iManufacturer>:<iProduct>:<serial-or-location>:...
inline bool isMbox2USBDevice(bool usbTransport, std::string_view name,
                             std::string_view uid) {
    if (!usbTransport) return false;
    const bool nameMatches = equalIgnoringCase(name, "Mbox 2") ||
                             equalIgnoringCase(name, "Digidesign Mbox 2");
    constexpr std::string_view uidPrefix =
        "AppleUSBAudioEngine:Digidesign:Mbox 2:";
    return nameMatches && uid.size() >= uidPrefix.size() &&
           uid.substr(0, uidPrefix.size()) == uidPrefix;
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
