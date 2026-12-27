import Foundation
import Darwin
import IOUSBHost
import IOKit

/// Owns one ordinary IOUSBHostInterface session after its service has been
/// discovered and the caller has chosen to attempt normal exclusive access.
///
/// Constructing this object can acquire the interface. It is therefore never
/// created automatically and must only be called from an explicitly approved
/// diagnostic or future user-initiated engine start.
final class Mbox2IOUSBHostInterfaceSession {
    private let interface: IOUSBHostInterface
    private var isDestroyed = false
    private(set) var activeAlternateSetting: Int?

    init(service: io_service_t) throws {
        self.interface = try IOUSBHostInterface(
            __ioService: service,
            options: IOUSBHostObjectInitOptions(rawValue: 0),
            queue: nil,
            interestHandler: nil
        )
    }

    /// Selects an alternate setting. This sends SET_INTERFACE and invalidates
    /// any pipes previously copied from this interface.
    func selectAlternateSetting(_ alternateSetting: Int) throws {
        guard !isDestroyed else {
            throw SessionError.sessionClosed
        }
        try interface.selectAlternateSetting(alternateSetting)
        activeAlternateSetting = alternateSetting
    }

    /// Copies a pipe only after the caller has explicitly selected the
    /// intended alternate setting.
    func copyPipe(withAddress address: Int) throws -> IOUSBHostPipe {
        guard !isDestroyed else {
            throw SessionError.sessionClosed
        }
        guard activeAlternateSetting != nil else {
            throw SessionError.alternateSettingNotSelected
        }
        return try interface.copyPipe(withAddress: address)
    }

    /// Supplies the frame clock associated with this owned interface session.
    var frameClock: IOUSBHostObject {
        interface
    }

    func close() {
        guard !isDestroyed else { return }
        isDestroyed = true
        activeAlternateSetting = nil
        interface.destroy()
    }

    deinit {
        close()
    }

    private enum SessionError: LocalizedError {
        case sessionClosed
        case alternateSettingNotSelected

        var errorDescription: String? {
            switch self {
            case .sessionClosed:
                return "The IOUSBHost interface session has already been closed."
            case .alternateSettingNotSelected:
                return "Select the required alternate setting before copying an endpoint pipe."
            }
        }
    }
}

nonisolated struct Mbox2USBControllerClockSample: Sendable {
    let microframeNumber: UInt64
    let frameNumber: UInt64
    let hostTime: IOUSBHostTime

    /// Number of 125-microsecond microframes elapsed within this 1-ms USB frame.
    var microframeOffsetWithinFrame: UInt64 {
        Mbox2USBFrameScheduler.controllerMicroframeOffset(fromMicroframe: microframeNumber)
    }

    /// Host absolute time adjusted back to the start of the containing USB frame.
    /// Returns nil if the Mach timebase cannot be read or the offset underflows.
    var frameBoundaryHostTime: IOUSBHostTime? {
        var timebase = mach_timebase_info_data_t()
        guard mach_timebase_info(&timebase) == KERN_SUCCESS,
              timebase.numer != 0 else {
            return nil
        }

        let (offsetNanoseconds, nanosecondOverflow) =
            microframeOffsetWithinFrame.multipliedReportingOverflow(
                by: 125_000
            )
        guard !nanosecondOverflow else {
            return nil
        }

        // Convert nanoseconds to Mach absolute-time ticks without allowing
        // an intermediate UInt64 multiplication to wrap. A failed conversion
        // invalidates this clock sample; it must never produce a false anchor.
        let (scaledOffset, tickOverflow) =
            offsetNanoseconds.multipliedReportingOverflow(
                by: UInt64(timebase.denom)
            )
        guard !tickOverflow else {
            return nil
        }
        let offsetTicks = scaledOffset / UInt64(timebase.numer)
        guard hostTime >= offsetTicks else {
            return nil
        }
        return hostTime - offsetTicks
    }

    /// Associates a known absolute audio sample index with a scheduled USB
    /// frame boundary. The future host time is projected from the controller
    /// microframe/host-time pair; it is not taken from a completion callback.
    func hardwareClockAnchor(
        sampleTime: UInt64,
        atUSBFrameNumber targetFrame: UInt64
    ) -> Mbox2USBHardwareClockAnchor? {
        guard let frameBoundary = frameBoundaryHostTime else {
            return nil
        }

        var timebase = mach_timebase_info_data_t()
        guard mach_timebase_info(&timebase) == KERN_SUCCESS,
              timebase.numer != 0 else {
            return nil
        }

        let (nanosecondTicks, overflow) =
            UInt64(1_000_000).multipliedReportingOverflow(
                by: UInt64(timebase.denom)
            )
        guard !overflow else {
            return nil
        }
        let ticksPerFrame = nanosecondTicks / UInt64(timebase.numer)
        guard ticksPerFrame > 0,
              let projectedHostTime = try? Mbox2USBFrameScheduler.hostTime(
                forUSBFrameNumber: targetFrame,
                anchoredAt: frameNumber,
                anchorHostTime: frameBoundary,
                ticksPerUSBFrame: ticksPerFrame
              ) else {
            return nil
        }

        return Mbox2USBHardwareClockAnchor(
            usbFrameNumber: targetFrame,
            sampleTime: sampleTime,
            hostTime: projectedHostTime
        )
    }
}

/// A single completed transaction from an asynchronous isochronous request.
nonisolated struct Mbox2IsochronousFrameResult: Sendable {
    let offset: UInt32
    let requestedBytes: UInt32
    let transferredBytes: UInt32
    let status: IOReturn
    /// Observed completion time; may repeat across transactions and is not
    /// treated as the USB frame boundary or sample-clock anchor.
    let timeStamp: IOUSBHostTime
}

/// The copied result of one IOUSBHostPipe isochronous request.
nonisolated struct Mbox2IsochronousTransferResult: Sendable {
    let requestID: UInt64
    let transferStatus: IOReturn
    let frames: [Mbox2IsochronousFrameResult]
    let payload: Data
    /// Original submit-time timeline; nil only for legacy callers that have
    /// not yet been migrated to the explicit engine request context.
    let timeline: Mbox2USBRequestTimeline?
}

/// Thin asynchronous transport wrapper around an already-created IOUSBHostPipe
/// and its associated IOUSBHostObject frame clock.
///
/// This uses Apple's current transaction-list API. The older
/// IOUSBHostIsochronousFrame API is intentionally not used because Apple
/// documents that frame structure as discouraged in favour of
/// IOUSBHostIsochronousTransaction.
///
/// This type deliberately does not discover, open, claim, seize, or reconfigure
/// USB interfaces. The caller must supply a pipe obtained through an interface
/// session it already owns by ordinary access. In particular, this class must
/// not be used to bypass macOS ownership of Mbox 2 interfaces 2, 4, or 5.
///
/// The transaction list and NSMutableData are retained until IOUSBHost invokes
/// the completion handler. Transaction metadata is copied in that callback;
/// payload copying and the client callback are dispatched to a non-real-time
/// queue.
nonisolated final class Mbox2IOUSBHostIsochronousTransport: @unchecked Sendable {
    private struct PendingRequest: @unchecked Sendable {
        let data: NSMutableData
        let transactionList: UnsafeMutablePointer<IOUSBHostIsochronousTransaction>
        let transactionCount: Int
        let requestID: UInt64
        let timeline: Mbox2USBRequestTimeline?
        let completion: (Mbox2IsochronousTransferResult) -> Void
    }

    private let pipe: IOUSBHostPipe
    private let frameClock: IOUSBHostObject
    private let completionQueue: DispatchQueue
    private let lock = NSLock()
    private var nextRequestID: UInt64 = 1
    private var acceptsRequests = true
    private var pending: [UInt64: PendingRequest] = [:]

    init(
        alreadyOpenedPipe: IOUSBHostPipe,
        frameClock: IOUSBHostObject,
        completionQueue: DispatchQueue = DispatchQueue(
            label: "org.mbox2control.usb-isochronous-completions",
            qos: .userInitiated
        )
    ) {
        self.pipe = alreadyOpenedPipe
        self.frameClock = frameClock
        self.completionQueue = completionQueue
    }

    /// Reads the controller's microframe counter and converts it to the
    /// USB frame number expected by IOUSBHostPipe's firstFrameNumber parameter.
    /// USB has eight 125-us microframes per 1-ms frame. Apple documents
    /// currentMicroframeWithTime:error: as the current controller microframe;
    /// frameNumberWithTime: (where available) is the same count with the
    /// microframe portion omitted.
    func currentControllerClockSample() throws -> Mbox2USBControllerClockSample {
        var microframe: UInt64 = 0
        var hostTime: IOUSBHostTime = 0
        let result = Mbox2IOUSBHostReadCurrentMicroframe(
            Unmanaged.passUnretained(frameClock).toOpaque(),
            &microframe,
            &hostTime
        )
        guard result == kIOReturnSuccess, microframe != 0 else {
            throw TransportError.frameClockUnavailable
        }
        return Mbox2USBControllerClockSample(
            microframeNumber: microframe,
            frameNumber: Mbox2USBFrameScheduler.controllerFrameNumber(fromMicroframe: microframe),
            hostTime: hostTime
        )
    }

    func currentControllerFrameNumber() throws -> UInt64 {
        try currentControllerClockSample().frameNumber
    }

    /// Calculates the original driver's coordinated stream start target.
    /// The asynchronous default path aligns the current-frame + 2 target
    /// upward to a four-frame boundary.
    func coordinatedStartFrameNumber(
        alignToFourFrameBoundary: Bool
    ) throws -> UInt64 {
        let currentFrame = try currentControllerFrameNumber()
        return try Mbox2USBFrameScheduler.coordinatedStart(
            currentFrame: currentFrame,
            alignToFourFrameBoundary: alignToFourFrameBoundary
        )
    }

    /// Stops accepting new requests. Requests already accepted remain retained
    /// until IOUSBHost invokes their completion handlers. This method does not
    /// abort transfers, destroy the pipe, or claim that a device-removal path
    /// has drained; the owner must keep the interface session alive until its
    /// own teardown policy has accounted for every accepted request.
    func stopAcceptingRequests() {
        lock.lock()
        acceptsRequests = false
        lock.unlock()
    }

    /// Enqueues an isochronous transfer on the supplied pipe.
    ///
    /// `transactionByteCounts` describes each contiguous USB transaction in
    /// the shared data buffer. For the original AdaptiveRead capture request,
    /// callers supply exactly two entries, one for each USB frame.
    ///
    /// `firstFrameNumber` must be supplied by a separate USB frame scheduler;
    /// this layer never guesses a frame number or silently requests "next".
    ///
    /// For IN transfers, pass nil for `outboundPayload`; a zeroed receive
    /// buffer of the required size is allocated. For OUT transfers, provide
    /// a payload whose length exactly equals the sum of transactionByteCounts.
    @discardableResult
    func enqueue(
        transactionByteCounts: [UInt32],
        firstFrameNumber: UInt64,
        outboundPayload: Data? = nil,
        timeline: Mbox2USBRequestTimeline? = nil,
        completion: @escaping (Mbox2IsochronousTransferResult) -> Void
    ) throws -> UInt64 {
        try Mbox2USBFrameScheduler
            .validatePackedStereoS24TransactionByteCounts(
                transactionByteCounts
            )
        guard firstFrameNumber != 0 else {
            throw TransportError.frameNumberRequired
        }
        try timeline?.validate(
            transactionByteCounts: transactionByteCounts,
            firstFrameNumber: firstFrameNumber
        )
        try timeline?.validatePayloadDirection(
            hasOutboundPayload: outboundPayload != nil
        )

        let offsets = try Mbox2USBFrameScheduler.transactionOffsets(
            for: transactionByteCounts
        )
        let totalBytes64 = transactionByteCounts.reduce(UInt64(0)) {
            $0 + UInt64($1)
        }
        guard totalBytes64 <= UInt64(Int.max) else {
            throw TransportError.bufferTooLarge
        }
        let totalBytes = Int(totalBytes64)

        let data: NSMutableData
        if let outboundPayload {
            guard outboundPayload.count == totalBytes else {
                throw TransportError.payloadLengthMismatch
            }
            data = NSMutableData(data: outboundPayload)
        } else {
            guard let receiveBuffer = NSMutableData(length: totalBytes) else {
                throw TransportError.bufferAllocationFailed
            }
            data = receiveBuffer
        }

        let transactions = UnsafeMutablePointer<IOUSBHostIsochronousTransaction>
            .allocate(capacity: transactionByteCounts.count)
        transactions.initialize(
            repeating: IOUSBHostIsochronousTransaction(),
            count: transactionByteCounts.count
        )
        for index in transactionByteCounts.indices {
            transactions[index].requestCount = transactionByteCounts[index]
            transactions[index].offset = offsets[index]
            transactions[index].options = []
        }

        let requestID: UInt64
        lock.lock()
        guard acceptsRequests else {
            lock.unlock()
            transactions.deinitialize(count: transactionByteCounts.count)
            transactions.deallocate()
            throw TransportError.transportStopped
        }
        guard nextRequestID != UInt64.max else {
            lock.unlock()
            transactions.deinitialize(count: transactionByteCounts.count)
            transactions.deallocate()
            throw TransportError.requestIDExhausted
        }
        requestID = nextRequestID
        nextRequestID += 1
        pending[requestID] = PendingRequest(
            data: data,
            transactionList: transactions,
            transactionCount: transactionByteCounts.count,
            requestID: requestID,
            timeline: timeline,
            completion: completion
        )
        lock.unlock()

        do {
            try pipe.enqueueIORequest(
                with: data,
                transactionList: transactions,
                transactionListCount: transactionByteCounts.count,
                firstFrameNumber: firstFrameNumber,
                options: []
            ) { [self] transferStatus, completedTransactions in
                complete(
                    requestID: requestID,
                    transferStatus: transferStatus,
                    completedTransactions: completedTransactions
                )
            }
        } catch {
            if let abandoned = takePending(requestID) {
                abandoned.transactionList.deinitialize(
                    count: abandoned.transactionCount
                )
                abandoned.transactionList.deallocate()
            }
            throw error
        }

        return requestID
    }

    /// Enqueues an audio request with mandatory immutable sample-timeline
    /// metadata. Production engine code should use this entry point rather
    /// than the legacy generic enqueue overload, so every audio completion can
    /// be associated with its generation, interface, sample range and USB
    /// frame schedule.
    ///
    /// Pass nil payload for capture (USB IN), or an exact packed-S24 payload
    /// for playback (USB OUT). The expected sample geometry and first frame
    /// are taken directly from the supplied timeline.
    @discardableResult
    func enqueueAudio(
        timeline: Mbox2USBRequestTimeline,
        outboundPayload: Data? = nil,
        completion: @escaping (Mbox2IsochronousTransferResult) -> Void
    ) throws -> UInt64 {
        try enqueue(
            transactionByteCounts: timeline.transactionByteCounts,
            firstFrameNumber: timeline.firstUSBFrameNumber,
            outboundPayload: outboundPayload,
            timeline: timeline,
            completion: completion
        )
    }

    private func takePending(_ requestID: UInt64) -> PendingRequest? {
        lock.lock()
        defer { lock.unlock() }
        return pending.removeValue(forKey: requestID)
    }

    private func complete(
        requestID: UInt64,
        transferStatus: IOReturn,
        completedTransactions: UnsafeMutablePointer<IOUSBHostIsochronousTransaction>
    ) {
        guard let request = takePending(requestID) else {
            return
        }

        // The transaction-list pointer supplied by IOUSBHost is valid for this
        // completion callback. Copy scalar metadata before returning.
        let transactionResults = (0..<request.transactionCount).map { index in
            Mbox2IsochronousFrameResult(
                offset: completedTransactions[index].offset,
                requestedBytes: completedTransactions[index].requestCount,
                transferredBytes: completedTransactions[index].completeCount,
                status: completedTransactions[index].status,
                timeStamp: completedTransactions[index].timeStamp
            )
        }

        request.transactionList.deinitialize(count: request.transactionCount)
        request.transactionList.deallocate()

        completionQueue.async {
            let payload = Data(
                bytes: request.data.bytes,
                count: request.data.length
            )
            request.completion(
                Mbox2IsochronousTransferResult(
                    requestID: request.requestID,
                    transferStatus: transferStatus,
                    frames: transactionResults,
                    payload: payload,
                    timeline: request.timeline
                )
            )
        }
    }

    private enum TransportError: LocalizedError {
        case invalidTransactionPlan
        case frameNumberRequired
        case frameClockUnavailable
        case bufferTooLarge
        case payloadLengthMismatch
        case bufferAllocationFailed
        case requestIDExhausted
        case transportStopped

        var errorDescription: String? {
            switch self {
            case .invalidTransactionPlan:
                return "The isochronous transaction plan is empty or invalid."
            case .frameNumberRequired:
                return "A scheduled first USB frame number is required."
            case .frameClockUnavailable:
                return "The USB controller did not return a valid current microframe number."
            case .bufferTooLarge:
                return "The requested isochronous buffer is too large."
            case .payloadLengthMismatch:
                return "The playback payload length does not match the transaction plan."
            case .bufferAllocationFailed:
                return "Could not allocate the isochronous receive buffer."
            case .requestIDExhausted:
                return "The isochronous request identifier space is exhausted."
            case .transportStopped:
                return "The isochronous transport has stopped accepting new requests."
            }
        }
    }
}
