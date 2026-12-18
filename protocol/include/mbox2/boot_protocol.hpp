#pragma once

#include <cstdint>

namespace mbox2::startup {

struct ControlRequestShape {
    std::uint8_t requestType;
    std::uint8_t request;
    std::uint16_t value;
    std::uint16_t index;
    std::uint16_t length;
};

// Original Mavericks FirmwareHandshake(false): response 0x01 means retry.
// A different one-byte response ends the legacy loop, but is not itself a
// proven READY value.
inline constexpr ControlRequestShape kMavericksFirmwareHandshakeFalse{
    0xC0, 0x85, 0x0001, 0x0001, 0x0001
};

// Distinct Linux/MboxDIY boot-status exchange. Linux interprets response[0]
// 0x01 as LOADING and 0x02 as READY. This is not interchangeable with the
// Mavericks one-byte request.
inline constexpr ControlRequestShape kLinuxBootStatus{
    0xC0, 0x85, 0x0001, 0x0000, 0x0012
};

enum class LegacyPollResult : std::uint8_t {
    transferFailed,
    retry,
    stoppedUnclassified,
};

constexpr LegacyPollResult evaluateMavericksPoll(
    bool transferSucceeded,
    std::uint32_t transferredBytes,
    std::uint8_t response) noexcept {
    if (!transferSucceeded || transferredBytes != 1) {
        return LegacyPollResult::transferFailed;
    }
    if (response == 0x01) {
        return LegacyPollResult::retry;
    }
    return LegacyPollResult::stoppedUnclassified;
}

enum class LinuxBootStatus : std::uint8_t {
    transferFailed,
    loading,
    ready,
    unknownResponse,
};

constexpr LinuxBootStatus evaluateLinuxBootStatus(
    bool transferSucceeded,
    std::uint32_t transferredBytes,
    std::uint8_t responseByte0) noexcept {
    if (!transferSucceeded || transferredBytes != 18) {
        return LinuxBootStatus::transferFailed;
    }
    if (responseByte0 == 0x01) {
        return LinuxBootStatus::loading;
    }
    if (responseByte0 == 0x02) {
        return LinuxBootStatus::ready;
    }
    return LinuxBootStatus::unknownResponse;
}

} // namespace mbox2::startup
