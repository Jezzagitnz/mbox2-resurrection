import Foundation

@main
struct Mbox2AudioBufferPoolTests {

    static func main() {

        var playback = Mbox2AudioBufferPool(
            direction: .playback,
            bufferCount: 3
        )

        precondition(
            playback.availableBufferIDs == [0, 1, 2],
            "All playback buffers must initially be available."
        )

        precondition(
            playback.beginWrite(bufferID: 0),
            "An available buffer must be writable."
        )

        precondition(
            playback.ownership(ofBuffer: 0) == .beingWritten,
            "The buffer must become owned by the producer."
        )

        precondition(
            !playback.beginRead(bufferID: 0),
            "A buffer being written must not be readable."
        )

        precondition(
            playback.publish(bufferID: 0),
            "A written buffer must be publishable."
        )

        precondition(
            playback.readyBufferIDs == [0],
            "Published buffer must be ready for the consumer."
        )

        precondition(
            playback.beginRead(bufferID: 0),
            "A published buffer must be readable."
        )

        precondition(
            !playback.beginWrite(bufferID: 0),
            "A buffer being read must not be overwritten."
        )

        precondition(
            playback.finishRead(bufferID: 0),
            "A consumed buffer must return to available."
        )

        precondition(
            playback.ownership(ofBuffer: 0) == .available,
            "A finished buffer must be available again."
        )

        print("PASS: Buffers begin available.")
        print("PASS: Producer can acquire an available buffer.")
        print("PASS: A buffer being written cannot be read.")
        print("PASS: Published buffers become ready for consumption.")
        print("PASS: Consumer can acquire a published buffer.")
        print("PASS: A buffer being read cannot be overwritten.")
        print("PASS: Consumed buffers return to available.")

        precondition(
            playback.beginWrite(bufferID: 1),
            "A second buffer must be independently writable."
        )

        precondition(
            playback.ownership(ofBuffer: 2) == .available,
            "Working on one buffer must not affect another."
        )

        print("PASS: Buffer slots operate independently.")

        precondition(
            !playback.beginWrite(bufferID: 99),
            "An unknown buffer ID must be rejected."
        )

        precondition(
            !playback.publish(bufferID: 2),
            "An available buffer cannot be published."
        )

        precondition(
            !playback.finishRead(bufferID: 1),
            "A buffer being written cannot be released as read."
        )

        print("PASS: Unknown buffers and invalid transitions are rejected.")

        var capture = Mbox2AudioBufferPool(
            direction: .capture,
            bufferCount: 2
        )

        precondition(capture.beginWrite(bufferID: 0))
        precondition(capture.publish(bufferID: 0))
        precondition(capture.beginRead(bufferID: 0))
        precondition(capture.finishRead(bufferID: 0))

        precondition(
            capture.availableBufferIDs == [0, 1],
            "Capture buffer must return to available after consumption."
        )

        print("PASS: Capture buffers complete the same ownership cycle.")
        print("ALL AUDIO BUFFER OWNERSHIP TESTS PASSED")
    }
}
