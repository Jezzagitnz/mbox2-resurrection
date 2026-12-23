import Foundation

/// Reproduces the original Mbox 2 controller-frame start calculation.
///
/// The original engine starts two USB frames ahead. Its asynchronous path
/// rounds that target up to a four-frame boundary. Request-list advancement
/// is kept separate: AdaptiveRead advances by two frames and AsyncWrite by
/// four frames per submitted list.
enum Mbox2USBFrameScheduler {
    enum ScheduleError: Error {
        case frameNumberOverflow
        case invalidFrameListLength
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
