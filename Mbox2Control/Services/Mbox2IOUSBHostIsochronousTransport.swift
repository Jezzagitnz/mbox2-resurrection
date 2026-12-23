import Foundation
import IOUSBHost

/// A single completed frame from an asynchronous isochronous request.
struct Mbox2IsochronousFrameResult {
    let requestedBytes: UInt32
    let transferredBytes: UInt32
    let status: IOReturn
}

/// The copied result of one IOUSBHostPipe isochronous request.
struct Mbox2IsochronousTransferResult {
    let requestID: UInt64
    let transferStatus: IOReturn
    let frames: [Mbox2IsochronousFrameResult]
    let payload: Data
}

/// Thin asynchronous transport wrapper around an already-created IOUSBHostPipe.
///
/// This type deliberately does not discover, open, claim, seize, or reconfigure
/// USB interfaces. The caller must supply a pipe obtained through an interface
/// session it already owns by ordinary access. In particular, this class must
/// not be used to bypass macOS ownership of Mbox 2 interfaces 2, 4, or 5.
///
/// The frame list and NSMutableData are retained until IOUSBHost invokes the
/// completion handler. Frame metadata is copied in that callback; payload
/// copying and the client callback are dispatched to a non-real-time queue.
final class Mbox2IOUSBHostIsochronousTransport {
    private struct PendingRequest {
        let data: NSMutableData
        let frameList: UnsafeMutablePointer<IOUSBHostIsochronousFrame>
        let frameCount: Int
        let requestID: UInt64
        let completion: (Mbox2IsochronousTransferResult) -> Void
    }

    private let pipe: IOUSBHostPipe
    private let completionQueue: DispatchQueue
    private let lock = NSLock()
    private var nextRequestID: UInt64 = 1
    private let maximumFramesPerRequest = 4
    private let maximumBytesPerUSBFrame: UInt32 = 296
    private let packedStereoS24FrameBytes: UInt32 = 6
    private var pending: [UInt64: PendingRequest] = [:]

    init(
        alreadyOpenedPipe: IOUSBHostPipe,
        completionQueue: DispatchQueue = DispatchQueue(
            label: "org.mbox2control.usb-isochronous-completions",
            qos: .userInitiated
        )
    ) {
        self.pipe = alreadyOpenedPipe
        self.completionQueue = completionQueue
    }

    /// Reads the USB controller's current frame counter from the already-open pipe.
    /// This is a host-controller timing query, not a USB endpoint transfer.
    func currentControllerFrameNumber() -> UInt64 {
        pipe.frameNumber(withTime: nil)
    }

    /// Calculates the original driver's coordinated stream start target.
    /// The asynchronous default path aligns the current-frame + 2 target
    /// upward to a four-frame boundary.
    func coordinatedStartFrameNumber(
        alignToFourFrameBoundary: Bool
    ) throws -> UInt64 {
        try Mbox2USBFrameScheduler.coordinatedStart(
            currentFrame: currentControllerFrameNumber(),
            alignToFourFrameBoundary: alignToFourFrameBoundary
        )
    }

    /// Enqueues an isochronous transfer on the supplied pipe.
    ///
    /// `frameByteCounts` describes the contiguous USB frame payload layout.
    /// For the original AdaptiveRead capture request, callers supply exactly
    /// two entries, one for each USB frame in the decoded frame list.
    ///
    /// `firstFrameNumber` must be supplied by a separate USB frame scheduler;
    /// this layer never guesses a frame number or silently requests "next".
    ///
    /// For IN transfers, pass nil for `outboundPayload`; a zeroed receive
    /// buffer of the required size is allocated. For OUT transfers, provide
    /// a payload whose length exactly equals the sum of frameByteCounts.
    @discardableResult
    func enqueue(
        frameByteCounts: [UInt32],
        firstFrameNumber: UInt64,
        outboundPayload: Data? = nil,
        completion: @escaping (Mbox2IsochronousTransferResult) -> Void
    ) throws -> UInt64 {
        guard !frameByteCounts.isEmpty,
              frameByteCounts.count <= maximumFramesPerRequest,
              frameByteCounts.allSatisfy({
                  $0 > 0 &&
                  $0 <= maximumBytesPerUSBFrame &&
                  $0 % packedStereoS24FrameBytes == 0
              }) else {
            throw TransportError.invalidFramePlan
        }
        guard firstFrameNumber != 0 else {
            throw TransportError.frameNumberRequired
        }

        let totalBytes64 = frameByteCounts.reduce(UInt64(0)) {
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

        let frames = UnsafeMutablePointer<IOUSBHostIsochronousFrame>
            .allocate(capacity: frameByteCounts.count)
        frames.initialize(
            repeating: IOUSBHostIsochronousFrame(),
            count: frameByteCounts.count
        )
        for index in frameByteCounts.indices {
            frames[index].requestCount = frameByteCounts[index]
        }

        let requestID: UInt64
        lock.lock()
        guard nextRequestID != UInt64.max else {
            lock.unlock()
            frames.deinitialize(count: frameByteCounts.count)
            frames.deallocate()
            throw TransportError.requestIDExhausted
        }
        requestID = nextRequestID
        nextRequestID += 1
        pending[requestID] = PendingRequest(
            data: data,
            frameList: frames,
            frameCount: frameByteCounts.count,
            requestID: requestID,
            completion: completion
        )
        lock.unlock()

        do {
            try pipe.enqueueIORequest(
                with: data,
                frameList: frames,
                frameListCount: frameByteCounts.count,
                firstFrameNumber: firstFrameNumber
            ) { [self] transferStatus, completedFrames in
                complete(
                    requestID: requestID,
                    transferStatus: transferStatus,
                    completedFrames: completedFrames
                )
            }
        } catch {
            if let abandoned = takePending(requestID) {
                abandoned.frameList.deinitialize(count: abandoned.frameCount)
                abandoned.frameList.deallocate()
            }
            throw error
        }

        return requestID
    }

    private func takePending(_ requestID: UInt64) -> PendingRequest? {
        lock.lock()
        defer { lock.unlock() }
        return pending.removeValue(forKey: requestID)
    }

    private func complete(
        requestID: UInt64,
        transferStatus: IOReturn,
        completedFrames: UnsafeMutablePointer<IOUSBHostIsochronousFrame>
    ) {
        guard let request = takePending(requestID) else {
            return
        }

        // The frame-list pointer supplied by IOUSBHost is valid for this
        // completion callback. Copy only scalar metadata before returning.
        let frameResults = (0..<request.frameCount).map { index in
            Mbox2IsochronousFrameResult(
                requestedBytes: completedFrames[index].requestCount,
                transferredBytes: completedFrames[index].completeCount,
                status: completedFrames[index].status
            )
        }

        request.frameList.deinitialize(count: request.frameCount)
        request.frameList.deallocate()

        completionQueue.async {
            let payload = Data(
                bytes: request.data.bytes,
                count: request.data.length
            )
            request.completion(
                Mbox2IsochronousTransferResult(
                    requestID: request.requestID,
                    transferStatus: transferStatus,
                    frames: frameResults,
                    payload: payload
                )
            )
        }
    }

    private enum TransportError: LocalizedError {
        case invalidFramePlan
        case frameNumberRequired
        case bufferTooLarge
        case payloadLengthMismatch
        case bufferAllocationFailed
        case requestIDExhausted

        var errorDescription: String? {
            switch self {
            case .invalidFramePlan:
                return "The isochronous frame plan is empty or invalid."
            case .frameNumberRequired:
                return "A scheduled first USB frame number is required."
            case .bufferTooLarge:
                return "The requested isochronous buffer is too large."
            case .payloadLengthMismatch:
                return "The playback payload length does not match the frame plan."
            case .bufferAllocationFailed:
                return "Could not allocate the isochronous receive buffer."
            case .requestIDExhausted:
                return "The isochronous request identifier space is exhausted."
            }
        }
    }
}
