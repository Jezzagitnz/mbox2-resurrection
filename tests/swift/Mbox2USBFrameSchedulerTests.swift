import Foundation

private func expect(
    _ condition: @autoclosure () throws -> Bool,
    _ message: String
) {
    do {
        let result = try condition()
        if !result {
            fatalError(message)
        }
    } catch {
        fatalError("\(message): \(error)")
    }
}

@main
struct Mbox2USBFrameSchedulerTests {
    static func main() {
    expect(
        Mbox2USBFrameScheduler.controllerFrameNumber(fromMicroframe: 0) == 0,
        "Microframe zero maps to controller frame zero"
    )
    expect(
        Mbox2USBFrameScheduler.controllerFrameNumber(fromMicroframe: 7) == 0,
        "The first eight controller microframe ticks belong to frame zero"
    )
    expect(
        Mbox2USBFrameScheduler.controllerFrameNumber(fromMicroframe: 8) == 1,
        "The eighth microframe boundary advances to frame one"
    )
    expect(
        Mbox2USBFrameScheduler.controllerFrameNumber(fromMicroframe: 15) == 1,
        "Microframe fifteen remains in frame one"
    )
    expect(
        Mbox2USBFrameScheduler.controllerFrameNumber(fromMicroframe: 16) == 2,
        "Microframe sixteen advances to frame two"
    )
    expect(
        Mbox2USBFrameScheduler.controllerMicroframeOffset(fromMicroframe: 15) == 7,
        "The within-frame offset is the low three microframe bits"
    )
    expect(
        Mbox2USBFrameScheduler.controllerMicroframeOffset(fromMicroframe: 16) == 0,
        "A frame boundary has zero microframe offset"
    )
    expect(
        Mbox2USBFrameScheduler.controllerFrameNumber(fromMicroframe: UInt64.max) == UInt64.max / 8,
        "Large controller microframe values convert without overflow"
    )
    expect(
        try Mbox2USBFrameScheduler.coordinatedStart(
            currentFrame: 100,
            alignToFourFrameBoundary: false
        ) == 102,
        "Unaligned start must be current frame + 2"
    )
    expect(
        try Mbox2USBFrameScheduler.coordinatedStart(
            currentFrame: 100,
            alignToFourFrameBoundary: true
        ) == 104,
        "Asynchronous start must round 102 up to the next four-frame boundary"
    )
    expect(
        try Mbox2USBFrameScheduler.coordinatedStart(
            currentFrame: 102,
            alignToFourFrameBoundary: true
        ) == 104,
        "Already aligned target must remain unchanged"
    )
    expect(
        try Mbox2USBFrameScheduler.coordinatedStart(
            currentFrame: 103,
            alignToFourFrameBoundary: true
        ) == 108,
        "Target 105 must round up to 108"
    )
    expect(
        try Mbox2USBFrameScheduler.nextListStart(
            previousStart: 104,
            frameCount: 2
        ) == 106,
        "AdaptiveRead two-frame lists must advance by two"
    )
    expect(
        try Mbox2USBFrameScheduler.nextListStart(
            previousStart: 104,
            frameCount: 4
        ) == 108,
        "AsyncWrite four-frame lists must advance by four"
    )

    do {
        _ = try Mbox2USBFrameScheduler.coordinatedStart(
            currentFrame: UInt64.max - 1,
            alignToFourFrameBoundary: false
        )
        fatalError("Expected start-frame overflow to be rejected")
    } catch Mbox2USBFrameScheduler.ScheduleError.frameNumberOverflow {
        // Expected.
    } catch {
        fatalError("Unexpected scheduler error")
    }

    do {
        _ = try Mbox2USBFrameScheduler.nextListStart(
            previousStart: 100,
            frameCount: 0
        )
        fatalError("Expected an empty frame list to be rejected")
    } catch Mbox2USBFrameScheduler.ScheduleError.invalidFrameListLength {
        // Expected.
    } catch {
        fatalError("Unexpected scheduler error")
    }

    expect(
        try Mbox2USBFrameScheduler.transactionOffsets(for: [12, 18, 24]) == [0, 12, 30],
        "Transaction offsets must describe contiguous payload regions"
    )
    do {
        try Mbox2USBFrameScheduler.validatePackedStereoS24TransactionByteCounts(
            [6, 294, 288, 12]
        )
    } catch {
        fatalError("Valid packed stereo S24 frame geometry was rejected: \(error)")
    }
    do {
        try Mbox2USBFrameScheduler.validatePackedStereoS24TransactionByteCounts(
            [6, 300]
        )
        fatalError("Expected a transaction larger than 296 bytes to be rejected")
    } catch Mbox2USBFrameScheduler.ScheduleError.invalidPackedStereoS24TransactionGeometry {
        // Expected.
    } catch {
        fatalError("Unexpected geometry validation error")
    }
    do {
        try Mbox2USBFrameScheduler.validatePackedStereoS24TransactionByteCounts(
            [7]
        )
        fatalError("Expected a non-integral stereo S24 frame to be rejected")
    } catch Mbox2USBFrameScheduler.ScheduleError.invalidPackedStereoS24TransactionGeometry {
        // Expected.
    } catch {
        fatalError("Unexpected geometry validation error")
    }
    do {
        try Mbox2USBFrameScheduler.validatePackedStereoS24TransactionByteCounts(
            [6, 6, 6, 6, 6]
        )
        fatalError("Expected more than four USB frames to be rejected")
    } catch Mbox2USBFrameScheduler.ScheduleError.invalidPackedStereoS24TransactionGeometry {
        // Expected.
    } catch {
        fatalError("Unexpected geometry validation error")
    }

    do {
        _ = try Mbox2USBFrameScheduler.transactionOffsets(for: [])
        fatalError("Expected an empty transaction layout to be rejected")
    } catch Mbox2USBFrameScheduler.ScheduleError.invalidTransactionLayout {
        // Expected.
    } catch {
        fatalError("Unexpected scheduler error")
    }

    do {
        _ = try Mbox2USBFrameScheduler.transactionOffsets(for: [12, 0])
        fatalError("Expected a zero-length audio transaction to be rejected")
    } catch Mbox2USBFrameScheduler.ScheduleError.invalidTransactionLayout {
        // Expected.
    } catch {
        fatalError("Unexpected scheduler error")
    }

    do {
        _ = try Mbox2USBFrameScheduler.transactionOffsets(for: [UInt32.max, 1])
        fatalError("Expected transaction offset overflow to be rejected")
    } catch Mbox2USBFrameScheduler.ScheduleError.invalidTransactionLayout {
        // Expected.
    } catch {
        fatalError("Unexpected scheduler error")
    }


    let clockAnchor = Mbox2USBHardwareClockAnchor(
        usbFrameNumber: 100,
        sampleTime: 4800,
        hostTime: 9_000_000
    )
    expect(
        try Mbox2USBFrameScheduler.hostTime(
            forUSBFrameNumber: 105,
            anchoredAt: clockAnchor.usbFrameNumber,
            anchorHostTime: clockAnchor.hostTime,
            ticksPerUSBFrame: 1_000_000
        ) == 14_000_000,
        "Future frame host time must advance by one millisecond per full-speed USB frame"
    )
    let nextClockAnchor = try! Mbox2USBFrameScheduler.advance(
        clockAnchor,
        bySampleFrames: 48,
        ticksPerUSBFrame: 1_000_000
    )
    expect(
        nextClockAnchor.usbFrameNumber == 101 &&
        nextClockAnchor.sampleTime == 4848 &&
        nextClockAnchor.hostTime == 10_000_000,
        "Clock anchor advances one USB frame and the expected sample count"
    )
    do {
        _ = try Mbox2USBFrameScheduler.hostTime(
            forUSBFrameNumber: 99,
            anchoredAt: 100,
            anchorHostTime: 9_000_000,
            ticksPerUSBFrame: 1_000_000
        )
        fatalError("A frame before the clock anchor must be rejected")
    } catch Mbox2USBFrameScheduler.ScheduleError.frameNumberBeforeClockAnchor {
        // Expected.
    } catch {
        fatalError("Unexpected clock projection error")
    }
    do {
        _ = try Mbox2USBFrameScheduler.hostTime(
            forUSBFrameNumber: UInt64.max,
            anchoredAt: 0,
            anchorHostTime: 0,
            ticksPerUSBFrame: UInt64.max
        )
        fatalError("Host-time multiplication overflow must be rejected")
    } catch Mbox2USBFrameScheduler.ScheduleError.hostTimeOverflow {
        // Expected.
    } catch {
        fatalError("Unexpected clock projection overflow error")
    }
    do {
        _ = try Mbox2USBFrameScheduler.advance(
            clockAnchor,
            bySampleFrames: 48,
            ticksPerUSBFrame: 0
        )
        fatalError("A zero USB-frame duration must be rejected")
    } catch Mbox2USBFrameScheduler.ScheduleError.invalidFrameDuration {
        // Expected.
    } catch {
        fatalError("Unexpected clock-frame duration error")
    }

    do {
        _ = try Mbox2USBFrameScheduler.advance(
            Mbox2USBHardwareClockAnchor(
                usbFrameNumber: 1,
                sampleTime: UInt64.max,
                hostTime: 1
            ),
            bySampleFrames: 1,
            ticksPerUSBFrame: 1
        )
        fatalError("Sample-time overflow must be rejected")
    } catch Mbox2USBFrameScheduler.ScheduleError.sampleTimeOverflow {
        // Expected.
    } catch {
        fatalError("Unexpected sample-time overflow error")
    }
    do {
        _ = try Mbox2USBFrameScheduler.advance(
            Mbox2USBHardwareClockAnchor(
                usbFrameNumber: 1,
                sampleTime: 1,
                hostTime: UInt64.max
            ),
            bySampleFrames: 1,
            ticksPerUSBFrame: 1
        )
        fatalError("Host-time overflow during clock advance must be rejected")
    } catch Mbox2USBFrameScheduler.ScheduleError.hostTimeOverflow {
        // Expected.
    } catch {
        fatalError("Unexpected host-time overflow error")
    }
    do {
        _ = try Mbox2USBFrameScheduler.advance(
            Mbox2USBHardwareClockAnchor(
                usbFrameNumber: UInt64.max,
                sampleTime: 1,
                hostTime: 1
            ),
            bySampleFrames: 1,
            ticksPerUSBFrame: 1
        )
        fatalError("USB frame-number overflow during clock advance must be rejected")
    } catch Mbox2USBFrameScheduler.ScheduleError.frameNumberOverflow {
        // Expected.
    } catch {
        fatalError("Unexpected frame-number overflow error")
    }

    let captureTimeline = try! Mbox2USBRequestTimeline(
        interfaceNumber: 4,
        generation: 7,
        firstSampleTime: 9_600,
        firstUSBFrameNumber: 1_024,
        expectedSampleFrames: [48, 48]
    )
    expect(
        captureTimeline.transactionByteCounts == [288, 288],
        "Request geometry must be derived from the submitted expected sample counts"
    )
    expect(
        captureTimeline.sampleFrameCount == 96,
        "The request context must retain its absolute expected sample span"
    )
    do {
        try captureTimeline.validate(
            transactionByteCounts: [288, 288],
            firstFrameNumber: 1_024
        )
    } catch {
        fatalError("A matching submit-time timeline was rejected: \\(error)")
    }
    do {
        try captureTimeline.validatePayloadDirection(hasOutboundPayload: false)
    } catch {
        fatalError("Capture interfaces must accept IN requests without an outbound payload: \\(error)")
    }
    do {
        try captureTimeline.validatePayloadDirection(hasOutboundPayload: true)
        fatalError("Capture interfaces must reject an outbound playback payload")
    } catch Mbox2USBFrameScheduler.ScheduleError.invalidRequestDirection {
        // Expected.
    } catch {
        fatalError("Unexpected capture direction validation error")
    }
    do {
        try captureTimeline.validate(
            transactionByteCounts: [288, 282],
            firstFrameNumber: 1_024
        )
        fatalError("A short-packet byte count must not replace expected request geometry")
    } catch Mbox2USBFrameScheduler.ScheduleError.invalidRequestTimeline {
        // Expected: completion byte counts are not valid submit-time metadata.
    } catch {
        fatalError("Unexpected request-timeline validation error")
    }
    do {
        try captureTimeline.validate(
            transactionByteCounts: [288, 288],
            firstFrameNumber: 1_025
        )
        fatalError("A timeline must not be attached to a different scheduled USB frame")
    } catch Mbox2USBFrameScheduler.ScheduleError.invalidRequestTimeline {
        // Expected.
    } catch {
        fatalError("Unexpected request-frame validation error")
    }
    let playbackTimeline = try! Mbox2USBRequestTimeline(
        interfaceNumber: 2,
        generation: 7,
        firstSampleTime: 9_696,
        firstUSBFrameNumber: 1_028,
        expectedSampleFrames: [48, 48, 48, 48]
    )
    expect(
        playbackTimeline.transactionByteCounts == [288, 288, 288, 288],
        "Interface-2 AsyncWrite context must preserve its four-transaction request shape"
    )
    do {
        try playbackTimeline.validatePayloadDirection(hasOutboundPayload: true)
    } catch {
        fatalError("Playback interface must accept an outbound packed-S24 payload: \\(error)")
    }
    do {
        try playbackTimeline.validatePayloadDirection(hasOutboundPayload: false)
        fatalError("Playback interface must reject an empty outbound payload")
    } catch Mbox2USBFrameScheduler.ScheduleError.invalidRequestDirection {
        // Expected.
    } catch {
        fatalError("Unexpected playback direction validation error")
    }
    do {
        _ = try Mbox2USBRequestTimeline(
            interfaceNumber: 4,
            generation: 7,
            firstSampleTime: 0,
            firstUSBFrameNumber: 1,
            expectedSampleFrames: [48, 48, 48, 48]
        )
        fatalError("AdaptiveRead capture interfaces must use exactly two transactions")
    } catch Mbox2USBFrameScheduler.ScheduleError.invalidRequestTimeline {
        // Expected.
    } catch {
        fatalError("Unexpected capture transaction-count validation error")
    }
    do {
        _ = try Mbox2USBRequestTimeline(
            interfaceNumber: 2,
            generation: 7,
            firstSampleTime: 0,
            firstUSBFrameNumber: 1,
            expectedSampleFrames: [48, 48]
        )
        fatalError("AsyncWrite playback interface must use exactly four transactions")
    } catch Mbox2USBFrameScheduler.ScheduleError.invalidRequestTimeline {
        // Expected.
    } catch {
        fatalError("Unexpected playback transaction-count validation error")
    }
    do {
        _ = try Mbox2USBRequestTimeline(
            interfaceNumber: 4,
            generation: 0,
            firstSampleTime: 0,
            firstUSBFrameNumber: 1,
            expectedSampleFrames: [48, 48]
        )
        fatalError("A zero generation must be rejected")
    } catch Mbox2USBFrameScheduler.ScheduleError.invalidRequestTimeline {
        // Expected.
    } catch {
        fatalError("Unexpected generation validation error")
    }
    do {
        _ = try Mbox2USBRequestTimeline(
            interfaceNumber: 3,
            generation: 7,
            firstSampleTime: 0,
            firstUSBFrameNumber: 1,
            expectedSampleFrames: [48, 48]
        )
        fatalError("An unrelated interface number must be rejected")
    } catch Mbox2USBFrameScheduler.ScheduleError.invalidRequestTimeline {
        // Expected.
    } catch {
        fatalError("Unexpected interface validation error")
    }
    do {
        _ = try Mbox2USBRequestTimeline(
            interfaceNumber: 5,
            generation: 7,
            firstSampleTime: UInt64.max - 10,
            firstUSBFrameNumber: 1,
            expectedSampleFrames: [48, 48]
        )
        fatalError("A request whose absolute sample range overflows must be rejected")
    } catch Mbox2USBFrameScheduler.ScheduleError.sampleTimeOverflow {
        // Expected.
    } catch {
        fatalError("Unexpected sample-range overflow error")
    }

    print("Mbox 2 USB frame scheduler tests passed")
    }
}
