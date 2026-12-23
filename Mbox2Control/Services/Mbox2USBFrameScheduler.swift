import Foundation

/// Reproduces the original Mbox 2 controller-frame start calculation.
///
/// The original engine starts two USB frames ahead. Its asynchronous path
/// rounds that target up to a four-frame boundary. Request-list advancement
/// is kept separate: AdaptiveRead advances by two frames and AsyncWrite by
/// four frames per submitted list.
nonisolated enum Mbox2USBFrameScheduler {
    enum ScheduleError: Error {
        case frameNumberOverflow
        case invalidFrameListLength
        case invalidTransactionLayout
        case invalidPackedStereoS24TransactionGeometry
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
            nextOffset += UInt64(byteCount)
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
