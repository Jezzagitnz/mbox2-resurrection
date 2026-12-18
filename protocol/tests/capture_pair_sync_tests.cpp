#include "mbox2/capture_pair_sync.hpp"

#include <cassert>
#include <cstdint>

using namespace mbox2::audio;

int main() {
    CapturePairSynchronizer<2> sync;
    FourChannelCaptureSample output{};

    // One endpoint arriving first is held, never published as a partial frame.
    assert(sync.submit(4, {100, 1, 2}) == CaptureSubmitResult::accepted);
    auto status = sync.pop(output);
    assert(status.result == CapturePairResult::waiting);
    assert(sync.pendingInterface4() == 1);
    assert(sync.pendingInterface5() == 0);

    // The second endpoint completes the exact same sample time.
    assert(sync.submit(5, {100, 3, 4}) == CaptureSubmitResult::accepted);
    status = sync.pop(output);
    assert(status.result == CapturePairResult::paired);
    assert(output.sampleTime == 100);
    assert((output.channels == std::array<std::int32_t, 4>{1, 2, 3, 4}));
    assert(sync.pendingInterface4() == 0);
    assert(sync.pendingInterface5() == 0);

    // Out-of-order callback arrival is okay when the sample-time keys match.
    assert(sync.submit(5, {102, 30, 40}) == CaptureSubmitResult::accepted);
    assert(sync.submit(4, {101, 10, 20}) == CaptureSubmitResult::accepted);
    assert(sync.submit(4, {102, 30, 40}) == CaptureSubmitResult::accepted);
    assert(sync.submit(5, {101, 10, 20}) == CaptureSubmitResult::accepted);

    status = sync.pop(output);
    assert(status.result == CapturePairResult::paired && output.sampleTime == 101);
    status = sync.pop(output);
    assert(status.result == CapturePairResult::paired && output.sampleTime == 102);

    // Different earliest timestamps are a hard desynchronisation, not a mix.
    assert(sync.submit(4, {103, 1, 2}) == CaptureSubmitResult::accepted);
    assert(sync.submit(5, {104, 3, 4}) == CaptureSubmitResult::accepted);
    status = sync.pop(output);
    assert(status.result == CapturePairResult::desynchronised);
    assert(status.interface4SampleTime == 103);
    assert(status.interface5SampleTime == 104);
    assert(output.sampleTime == 102); // no partial or mismatched output published

    // Bad interfaces, out-of-range PCM, duplicate and stale timestamps fail.
    assert(sync.submit(2, {105, 1, 2}) == CaptureSubmitResult::invalidInterface);
    assert(sync.submit(4, {105, 8'388'608, 0}) == CaptureSubmitResult::invalidSample);
    assert(sync.submit(4, {103, 5, 6}) == CaptureSubmitResult::duplicateSampleTime);
    assert(sync.submit(4, {102, 5, 6}) == CaptureSubmitResult::staleSampleTime);

    // The bounded queue refuses overflow rather than overwriting pending data.
    sync.reset();
    assert(sync.submit(4, {200, 1, 2}) == CaptureSubmitResult::accepted);
    assert(sync.submit(4, {201, 3, 4}) == CaptureSubmitResult::accepted);
    assert(sync.submit(4, {202, 5, 6}) == CaptureSubmitResult::queueFull);
    assert(sync.pendingInterface4() == 2);

    sync.reset();
    assert(sync.pendingInterface4() == 0);
    assert(sync.pendingInterface5() == 0);
    return 0;
}
