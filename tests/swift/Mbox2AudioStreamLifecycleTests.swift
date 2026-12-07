import Foundation

@main
struct Mbox2AudioStreamLifecycleTests {

    static func main() {

        var playback = Mbox2AudioStreamLifecycle(stream: .stream0)
        var capture = Mbox2AudioStreamLifecycle(stream: .stream1)

        precondition(
            playback.state == .stopped && capture.state == .stopped,
            "Both streams must initially be stopped."
        )

        precondition(
            playback.transition(to: .starting),
            "Playback must be allowed to start."
        )

        precondition(
            playback.transition(to: .running),
            "Playback must be allowed to enter running state."
        )

        precondition(
            capture.state == .stopped,
            "Starting playback must not change capture state."
        )

        precondition(
            capture.transition(to: .starting),
            "Capture must be allowed to start independently."
        )

        precondition(
            capture.transition(to: .running),
            "Capture must be allowed to enter running state."
        )

        precondition(
            playback.transition(to: .stopping),
            "Running playback must be allowed to stop."
        )

        precondition(
            playback.transition(to: .stopped),
            "Stopping playback must return it to stopped."
        )

        precondition(
            capture.state == .running,
            "Stopping playback must not stop capture."
        )

        precondition(
            capture.transition(to: .stopping),
            "Running capture must be allowed to stop."
        )

        precondition(
            capture.transition(to: .stopped),
            "Stopping capture must return it to stopped."
        )

        print("PASS: Both streams begin stopped.")
        print("PASS: Playback and capture start independently.")
        print("PASS: Both streams can enter the running state.")
        print("PASS: Playback and capture stop independently.")

        var invalidLifecycle = Mbox2AudioStreamLifecycle(stream: .stream0)

        precondition(
            !invalidLifecycle.transition(to: .running),
            "A stopped stream must not jump directly to running."
        )

        precondition(
            invalidLifecycle.state == .stopped,
            "An invalid transition must leave the state unchanged."
        )

        precondition(
            !invalidLifecycle.transition(to: .stopping),
            "A stopped stream must not jump directly to stopping."
        )

        print("PASS: Invalid transitions are rejected.")

        var errorLifecycle = Mbox2AudioStreamLifecycle(stream: .stream1)

        precondition(errorLifecycle.transition(to: .starting))
        precondition(errorLifecycle.transition(to: .running))
        precondition(errorLifecycle.transition(to: .error))

        precondition(
            errorLifecycle.state == .error,
            "A stream must enter the error state when requested."
        )

        precondition(
            errorLifecycle.transition(to: .stopped),
            "An errored stream must be recoverable to stopped."
        )

        precondition(
            errorLifecycle.state == .stopped,
            "Error recovery must leave the stream stopped."
        )

        print("PASS: Runtime errors can be represented.")
        print("PASS: Error recovery returns a stream to stopped.")

        precondition(
            Mbox2AudioBufferRouting.route(for: .playback)
                == .playbackToDevice,
            "Playback buffers must route towards the device."
        )

        precondition(
            Mbox2AudioBufferRouting.route(for: .capture)
                == .captureFromDevice,
            "Capture buffers must route from the device."
        )

        precondition(
            Mbox2AudioBufferRouting.route(for: .unresolved) == nil,
            "Unresolved directions must not be routed."
        )

        print("PASS: Playback buffers route towards the device.")
        print("PASS: Capture buffers route from the device.")
        print("PASS: Unresolved directions are not routed.")

        print("ALL STREAM LIFECYCLE TESTS PASSED")
    }
}
