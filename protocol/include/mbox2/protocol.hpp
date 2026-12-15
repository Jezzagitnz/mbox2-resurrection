#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace mbox2::protocol {

struct UsbControlRequest {
    std::uint8_t bmRequestType;
    std::uint8_t bRequest;
    std::uint16_t wValue;
    std::uint16_t wIndex;
    std::uint16_t wLength;
};

// Exact request shape observed in the Mavericks 10.3.9f4 disassembly.
// The Boolean is preserved as an opaque input; its higher-level meaning is
// not assigned here.
constexpr UsbControlRequest makeMavericksFirmwareHandshakeRequest(
    bool flag) noexcept {
    return {0xC0, 0x85, static_cast<std::uint16_t>(flag ? 2 : 1), 0x0001, 0x0001};
}

// Separate Linux boot-status request from sound/usb/quirks.c.
// This is intentionally not merged with the Mavericks one-byte handshake.
constexpr UsbControlRequest makeLinuxBootStatusRequest() noexcept {
    return {0xC0, 0x85, 0x0001, 0x0000, 0x0012};
}

enum class MavericksHandshakeResult : std::uint8_t {
    transferFailed,
    malformedResponse,
    retryRequested,
    pollingLoopTerminated,
};

// Classify the observed Mavericks loop condition without performing I/O.
// A successful one-byte response of 0x01 requests another attempt after
// 300 ms. Any other one-byte value terminates the loop; it is NOT evidence
// that firmware was accepted or that the device is initialised.
constexpr MavericksHandshakeResult classifyMavericksFirmwareHandshake(
    bool transferSucceeded,
    std::size_t actualLength,
    std::uint8_t responseByte) noexcept {
    if (!transferSucceeded) {
        return MavericksHandshakeResult::transferFailed;
    }
    if (actualLength != 1) {
        return MavericksHandshakeResult::malformedResponse;
    }
    return responseByte == 0x01
        ? MavericksHandshakeResult::retryRequested
        : MavericksHandshakeResult::pollingLoopTerminated;
}

constexpr bool shouldRetryMavericksFirmwareHandshake(
    bool transferSucceeded,
    std::size_t actualLength,
    std::uint8_t responseByte) noexcept {
    return classifyMavericksFirmwareHandshake(
        transferSucceeded, actualLength, responseByte) ==
        MavericksHandshakeResult::retryRequested;
}

constexpr std::uint32_t kMavericksHandshakeRetryDelayMilliseconds = 300;
constexpr std::uint32_t kMavericksHandshakeMaximumRetries = 30;
constexpr std::uint32_t kLinuxBootStatusPollIntervalMilliseconds = 500;
constexpr std::uint32_t kLinuxBootStatusMaximumAttempts = 10;
constexpr std::size_t kLinuxBootStatusResponseLength = 18;
constexpr std::uint16_t kMbox2ExpectedConfigurationDescriptorLength = 646;

enum class LinuxBootStatus : std::uint8_t {
    malformedResponse,
    loading,
    ready,
    unknownValue,
};

inline LinuxBootStatus parseLinuxBootStatus(const std::uint8_t* bytes,
                                            std::size_t length) noexcept {
    if (bytes == nullptr || length < kLinuxBootStatusResponseLength) {
        return LinuxBootStatus::malformedResponse;
    }
    switch (bytes[0]) {
        case 0x01: return LinuxBootStatus::loading;
        case 0x02: return LinuxBootStatus::ready;
        default: return LinuxBootStatus::unknownValue;
    }
}

enum class LinuxBootPollDecision : std::uint8_t {
    malformedResponse,
    retryAfterDelay,
    ready,
    abortUnknownResponse,
    timedOut,
};

// Pure model of the Linux driver's bounded poll loop.
// completedAttempts is the number of status requests already completed,
// including the response being classified. No I/O or delay is performed.
constexpr LinuxBootPollDecision classifyLinuxBootPoll(
    LinuxBootStatus status,
    std::uint32_t completedAttempts) noexcept {
    if (status == LinuxBootStatus::malformedResponse) {
        return LinuxBootPollDecision::malformedResponse;
    }
    if (status == LinuxBootStatus::ready) {
        return LinuxBootPollDecision::ready;
    }
    if (status == LinuxBootStatus::unknownValue) {
        return LinuxBootPollDecision::abortUnknownResponse;
    }
    return completedAttempts >= kLinuxBootStatusMaximumAttempts
        ? LinuxBootPollDecision::timedOut
        : LinuxBootPollDecision::retryAfterDelay;
}

constexpr bool isExpectedMbox2ConfigurationDescriptorLength(
    std::uint16_t totalLength) noexcept {
    return totalLength == kMbox2ExpectedConfigurationDescriptorLength;
}

// Explicit valid-rate entries found in the Mavericks driver's table.
// These are not a claim about every possible mode/format combination.
constexpr std::array<std::uint32_t, 2> kMavericksValidSampleRates = {
    44100,
    48000,
};

} // namespace mbox2::protocol
