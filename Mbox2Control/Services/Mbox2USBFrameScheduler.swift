import Foundation


nonisolated struct Mbox2USBHardwareClockAnchor: Equatable, Sendable {
    let usbFrameNumber: UInt64
    let sampleTime: UInt64
    let hostTime: UInt64
}

/// Immutable submit-time metadata for one USB audio request.
///
/// This context is created by the engine before enqueue and travels with the
/// retained IOUSBHost request until its non-realtime completion is delivered.
/// It deliberately records expected sample frames independently of completed
/// byte counts and callback timestamps, so short packets cannot move the
/// absolute audio timeline.
nonisolated struct Mbox2USBRequestTimeline: Equatable, Sendable {
    let interfaceNumber: UInt8
    let generation: UInt64
    let firstSampleTime: UInt64
    let firstUSBFrameNumber: UInt64
    let expectedSampleFrames: [UInt16]

    init(
        interfaceNumber: UInt8,
        generation: UInt64,
        firstSampleTime: UInt64,
        firstUSBFrameNumber: UInt64,
        expectedSampleFrames: [UInt16]
    ) throws {
        let expectedTransactionCount = interfaceNumber == 2 ? 4 : 2
        guard [UInt8(2), 4, 5].contains(interfaceNumber),
              generation != 0,
              firstUSBFrameNumber != 0,
              expectedSampleFrames.count == expectedTransactionCount,
              expectedSampleFrames.allSatisfy({ $0 > 0 && $0 <= 49 }) else {
            throw Mbox2USBFrameScheduler.ScheduleError.invalidRequestTimeline
        }

        var total: UInt64 = 0
        for frames in expectedSampleFrames {
            let (next, overflow) = total.addingReportingOverflow(UInt64(frames))
            guard !overflow else {
                throw Mbox2USBFrameScheduler.ScheduleError.sampleTimeOverflow
            }
            total = next
        }
        let (_, sampleEndOverflow) = firstSampleTime.addingReportingOverflow(total)
        guard !sampleEndOverflow else {
            throw Mbox2USBFrameScheduler.ScheduleError.sampleTimeOverflow
        }

        self.interfaceNumber = interfaceNumber
        self.generation = generation
        self.firstSampleTime = firstSampleTime
        self.firstUSBFrameNumber = firstUSBFrameNumber
        self.expectedSampleFrames = expectedSampleFrames
    }

    /// Exact packed stereo S24 request geometry derived from the submit-time
    /// sample plan, never from the eventual short/complete transfer lengths.
    var transactionByteCounts: [UInt32] {
        expectedSampleFrames.map { UInt32($0) * 6 }
    }

    var sampleFrameCount: UInt64 {
        expectedSampleFrames.reduce(UInt64(0)) { $0 + UInt64($1) }
    }

    func validate(
        transactionByteCounts: [UInt32],
        firstFrameNumber: UInt64
    ) throws {
        guard firstUSBFrameNumber == firstFrameNumber,
              self.transactionByteCounts == transactionByteCounts else {
            throw Mbox2USBFrameScheduler.ScheduleError.invalidRequestTimeline
        }
    }

    /// Interface 2 is the playback OUT path; interfaces 4 and 5 are capture
    /// IN paths. Reject a payload/pipe-direction mismatch before enqueue.
    func validatePayloadDirection(hasOutboundPayload: Bool) throws {
        let directionMatches = interfaceNumber == 2
            ? hasOutboundPayload
            : !hasOutboundPayload
        guard directionMatches else {
            throw Mbox2USBFrameScheduler.ScheduleError.invalidRequestDirection
        }
    }
}

/// Reproduces the original Mbox 2 controller-frame start calculation.
///
/// The original engine starts two USB frames ahead. Its asynchronous path
/// rounds that target up to a four-frame boundary. Request-list advancement
/// is kept separate: AdaptiveRead advances by two frames and AsyncWrite by
/// four frames per submitted list.
nonisolated enum Mbox2USBFrameScheduler {
    enum ScheduleError: Error {
        case frameNumberOverflow
        case sampleTimeOverflow
        case frameNumberBeforeClockAnchor
        case invalidFrameDuration
        case hostTimeOverflow
        case invalidFrameListLength
        case invalidTransactionLayout
        case invalidPackedStereoS24TransactionGeometry
        case invalidRequestTimeline
        case invalidRequestDirection
    }

    /// Converts Apple's controller microframe counter to the frame index
    /// accepted by IOUSBHostPipe.firstFrameNumber. The controller counter
    /// advances in 125-us units; the frame index omits its three low
    /// microframe bits (eight ticks per 1-ms frame).
    static func controllerFrameNumber(fromMicroframe microframe: UInt64) -> UInt64 {
        microframe / 8
    }

    /// Returns the 125-us microframe offset within the containing 1-ms frame.
    static func controllerMicroframeOffset(fromMicroframe microframe: UInt64) -> UInt64 {
        microframe % 8
    }

    static func coordinatedStart(
        currentFrame: UInt64,
        alignToFourFrameBoundary: Bool
    ) throws -> UInt64 {
        let (target, startOverflow) = currentFrame.addingReportingOverflow(2)
        guard !startOverflow else {
            throw ScheduleError.frameNumberOverflow
        }

        guard alignToFourFrameBoundary else {
            return target
        }

        let remainder = target % 4
        guard remainder != 0 else {
            return target
        }

        let (aligned, alignmentOverflow) =
            target.addingReportingOverflow(4 - remainder)
        guard !alignmentOverflow else {
            throw ScheduleError.frameNumberOverflow
        }
        return aligned
    }


    /// Projects a USB frame boundary from a controller-clock anchor. The
    /// caller supplies Mach absolute-time ticks per 1-ms full-speed frame.
    /// Completion-handler timestamps are deliberately not used here because
    /// Apple defines them as observed completion times, which can repeat
    /// across multiple transactions under interrupt latency or system load.
    static func hostTime(
        forUSBFrameNumber targetFrame: UInt64,
        anchoredAt anchorFrame: UInt64,
        anchorHostTime: UInt64,
        ticksPerUSBFrame: UInt64
    ) throws -> UInt64 {
        guard ticksPerUSBFrame > 0 else {
            throw ScheduleError.invalidFrameDuration
        }
        guard targetFrame >= anchorFrame else {
            throw ScheduleError.frameNumberBeforeClockAnchor
        }
        let frameDelta = targetFrame - anchorFrame
        let (deltaTicks, multiplyOverflow) =
            frameDelta.multipliedReportingOverflow(by: ticksPerUSBFrame)
        guard !multiplyOverflow else {
            throw ScheduleError.hostTimeOverflow
        }
        let (projected, addOverflow) =
            anchorHostTime.addingReportingOverflow(deltaTicks)
        guard !addOverflow else {
            throw ScheduleError.hostTimeOverflow
        }
        return projected
    }

    /// Advances the absolute sample-time anchor by one USB frame. The sample
    /// count comes from the request's expected frame geometry, not its short
    /// packet byte count, so USB underruns do not compress the sample timeline.
    static func advance(
        _ anchor: Mbox2USBHardwareClockAnchor,
        bySampleFrames sampleFrames: UInt32,
        ticksPerUSBFrame: UInt64
    ) throws -> Mbox2USBHardwareClockAnchor {
        guard sampleFrames > 0 else {
            throw ScheduleError.invalidFrameListLength
        }
        let (nextFrame, frameOverflow) =
            anchor.usbFrameNumber.addingReportingOverflow(1)
        let (nextSample, sampleOverflow) =
            anchor.sampleTime.addingReportingOverflow(UInt64(sampleFrames))
        let (nextHostTime, timeOverflow) =
            anchor.hostTime.addingReportingOverflow(ticksPerUSBFrame)
        guard !frameOverflow else {
            throw ScheduleError.frameNumberOverflow
        }
        guard !sampleOverflow else {
            throw ScheduleError.sampleTimeOverflow
        }
        guard !timeOverflow else {
            throw ScheduleError.hostTimeOverflow
        }
        guard ticksPerUSBFrame > 0 else {
            throw ScheduleError.invalidFrameDuration
        }
        return Mbox2USBHardwareClockAnchor(
            usbFrameNumber: nextFrame,
            sampleTime: nextSample,
            hostTime: nextHostTime
        )
    }

    /// Validates the full-speed Mbox 2 packed stereo S24 transaction shape.
    /// Each USB frame is at most 296 bytes and contains whole six-byte stereo
    /// sample frames. A single request contains no more than four USB frames;
    /// this deliberately does not prescribe the request queue depth.
    static func validatePackedStereoS24TransactionByteCounts(
        _ byteCounts: [UInt32]
    ) throws {
        guard !byteCounts.isEmpty,
              byteCounts.count <= 4,
              byteCounts.allSatisfy({
                  $0 > 0 && $0 <= 296 && $0 % 6 == 0
              }) else {
            throw ScheduleError.invalidPackedStereoS24TransactionGeometry
        }
    }

    /// Computes contiguous data-buffer offsets for the modern
    /// IOUSBHostIsochronousTransaction API. Each transaction points into
    /// the same NSMutableData buffer; the offsets must fit UInt32.
    static func transactionOffsets(
        for byteCounts: [UInt32]
    ) throws -> [UInt32] {
        guard !byteCounts.isEmpty,
              byteCounts.allSatisfy({ $0 > 0 }) else {
            throw ScheduleError.invalidTransactionLayout
        }

        var offsets: [UInt32] = []
        offsets.reserveCapacity(byteCounts.count)
        var nextOffset: UInt64 = 0

        for byteCount in byteCounts {
            guard nextOffset <= UInt64(UInt32.max) else {
                throw ScheduleError.invalidTransactionLayout
            }
            offsets.append(UInt32(nextOffset))
            let (advancedOffset, overflow) =
                nextOffset.addingReportingOverflow(UInt64(byteCount))
            guard !overflow else {
                throw ScheduleError.invalidTransactionLayout
            }
            nextOffset = advancedOffset
        }

        guard nextOffset <= UInt64(UInt32.max) else {
            throw ScheduleError.invalidTransactionLayout
        }
        return offsets
    }

    static func nextListStart(
        previousStart: UInt64,
        frameCount: UInt32
    ) throws -> UInt64 {
        guard frameCount > 0 else {
            throw ScheduleError.invalidFrameListLength
        }
        let (next, overflow) =
            previousStart.addingReportingOverflow(UInt64(frameCount))
        guard !overflow else {
            throw ScheduleError.frameNumberOverflow
        }
        return next
    }
}
