#include "mbox2/protocol.hpp"

#include <array>
#include <cassert>
#include <cstdint>

using namespace mbox2::protocol;

int main() {
    const auto mavericksFalse = makeMavericksFirmwareHandshakeRequest(false);
    assert(mavericksFalse.bmRequestType == 0xC0);
    assert(mavericksFalse.bRequest == 0x85);
    assert(mavericksFalse.wValue == 0x0001);
    assert(mavericksFalse.wIndex == 0x0001);
    assert(mavericksFalse.wLength == 0x0001);

    const auto mavericksTrue = makeMavericksFirmwareHandshakeRequest(true);
    assert(mavericksTrue.wValue == 0x0002);
    assert(mavericksTrue.wIndex == 0x0001);
    assert(mavericksTrue.wLength == 0x0001);

    assert(kMavericksHandshakeRetryDelayMilliseconds == 300);
    assert(kMavericksHandshakeMaximumRetries == 30);
    assert(kLinuxBootStatusPollIntervalMilliseconds == 500);
    assert(kLinuxBootStatusMaximumAttempts == 10);
    assert(kLinuxBootStatusResponseLength == 18);
    assert(kMbox2ExpectedConfigurationDescriptorLength == 646);
    assert(isExpectedMbox2ConfigurationDescriptorLength(646));
    assert(!isExpectedMbox2ConfigurationDescriptorLength(645));
    assert(!isExpectedMbox2ConfigurationDescriptorLength(647));

    // The original Mavericks loop retries on 0x01; it does not accept it.
    assert(shouldRetryMavericksFirmwareHandshake(true, 1, 0x01));
    assert(!shouldRetryMavericksFirmwareHandshake(true, 1, 0x00));
    assert(!shouldRetryMavericksFirmwareHandshake(true, 1, 0x02));
    assert(!shouldRetryMavericksFirmwareHandshake(false, 1, 0x01));
    assert(!shouldRetryMavericksFirmwareHandshake(true, 0, 0x01));
    assert(!shouldRetryMavericksFirmwareHandshake(true, 2, 0x01));

    assert(classifyMavericksFirmwareHandshake(true, 1, 0x01) ==
           MavericksHandshakeResult::retryRequested);
    assert(classifyMavericksFirmwareHandshake(false, 1, 0x01) ==
           MavericksHandshakeResult::transferFailed);
    assert(classifyMavericksFirmwareHandshake(true, 0, 0x01) ==
           MavericksHandshakeResult::malformedResponse);
    assert(classifyMavericksFirmwareHandshake(true, 2, 0x01) ==
           MavericksHandshakeResult::malformedResponse);
    assert(classifyMavericksFirmwareHandshake(true, 1, 0x00) ==
           MavericksHandshakeResult::pollingLoopTerminated);
    assert(classifyMavericksFirmwareHandshake(true, 1, 0x02) ==
           MavericksHandshakeResult::pollingLoopTerminated);

    const auto linuxStatus = makeLinuxBootStatusRequest();
    assert(linuxStatus.bmRequestType == 0xC0);
    assert(linuxStatus.bRequest == 0x85);
    assert(linuxStatus.wValue == 0x0001);
    assert(linuxStatus.wIndex == 0x0000);
    assert(linuxStatus.wLength == 0x0012);

    std::array<std::uint8_t, kLinuxBootStatusResponseLength> response{};
    response[0] = 0x01;
    const auto loading = parseLinuxBootStatus(response.data(), response.size());
    assert(loading == LinuxBootStatus::loading);
    assert(classifyLinuxBootPoll(loading, 1) ==
           LinuxBootPollDecision::retryAfterDelay);
    assert(classifyLinuxBootPoll(loading, 9) ==
           LinuxBootPollDecision::retryAfterDelay);
    assert(classifyLinuxBootPoll(loading, 10) ==
           LinuxBootPollDecision::timedOut);

    response[0] = 0x02;
    const auto ready = parseLinuxBootStatus(response.data(), response.size());
    assert(ready == LinuxBootStatus::ready);
    assert(classifyLinuxBootPoll(ready, 1) == LinuxBootPollDecision::ready);
    assert(classifyLinuxBootPoll(ready, 10) == LinuxBootPollDecision::ready);

    response[0] = 0x7F;
    const auto unknown = parseLinuxBootStatus(response.data(), response.size());
    assert(unknown == LinuxBootStatus::unknownValue);
    assert(classifyLinuxBootPoll(unknown, 1) ==
           LinuxBootPollDecision::abortUnknownResponse);

    assert(parseLinuxBootStatus(nullptr, response.size()) ==
           LinuxBootStatus::malformedResponse);
    assert(parseLinuxBootStatus(response.data(), 1) ==
           LinuxBootStatus::malformedResponse);
    assert(classifyLinuxBootPoll(LinuxBootStatus::malformedResponse, 1) ==
           LinuxBootPollDecision::malformedResponse);

    assert(kMavericksValidSampleRates[0] == 44100);
    assert(kMavericksValidSampleRates[1] == 48000);

    return 0;
}
