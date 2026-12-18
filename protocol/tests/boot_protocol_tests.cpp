#include "mbox2/boot_protocol.hpp"

#include <cassert>

using namespace mbox2::startup;

int main() {
    assert(kMavericksFirmwareHandshakeFalse.requestType == 0xC0);
    assert(kMavericksFirmwareHandshakeFalse.request == 0x85);
    assert(kMavericksFirmwareHandshakeFalse.value == 1);
    assert(kMavericksFirmwareHandshakeFalse.index == 1);
    assert(kMavericksFirmwareHandshakeFalse.length == 1);

    assert(kLinuxBootStatus.requestType == 0xC0);
    assert(kLinuxBootStatus.request == 0x85);
    assert(kLinuxBootStatus.value == 1);
    assert(kLinuxBootStatus.index == 0);
    assert(kLinuxBootStatus.length == 18);

    assert(evaluateMavericksPoll(true, 1, 0x01) == LegacyPollResult::retry);
    assert(evaluateMavericksPoll(true, 1, 0x00) == LegacyPollResult::stoppedUnclassified);
    assert(evaluateMavericksPoll(true, 1, 0x02) == LegacyPollResult::stoppedUnclassified);
    assert(evaluateMavericksPoll(false, 1, 0x02) == LegacyPollResult::transferFailed);
    assert(evaluateMavericksPoll(true, 0, 0x02) == LegacyPollResult::transferFailed);
    assert(evaluateMavericksPoll(true, 2, 0x02) == LegacyPollResult::transferFailed);

    assert(evaluateLinuxBootStatus(true, 18, 0x01) == LinuxBootStatus::loading);
    assert(evaluateLinuxBootStatus(true, 18, 0x02) == LinuxBootStatus::ready);
    assert(evaluateLinuxBootStatus(true, 18, 0x00) == LinuxBootStatus::unknownResponse);
    assert(evaluateLinuxBootStatus(false, 18, 0x02) == LinuxBootStatus::transferFailed);
    assert(evaluateLinuxBootStatus(true, 1, 0x02) == LinuxBootStatus::transferFailed);
    return 0;
}
