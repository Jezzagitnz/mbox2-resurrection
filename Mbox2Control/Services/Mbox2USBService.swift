
import Foundation
import IOKit
import IOUSBHost
import CoreFoundation

struct Mbox2USBInterfaceInfo {
    let vendorID: UInt16
    let productID: UInt16
    let interfaceNumber: UInt16
    let discoveryPath: String
}

struct Mbox2USBPipeInfo: Identifiable {
    let pipeReference: UInt8
    let direction: UInt8
    let endpointNumber: UInt8
    let transferType: UInt8
    let maxPacketSize: UInt16
    let interval: UInt8

    var id: UInt8 { pipeReference }

    var endpointAddress: UInt8? {
        switch direction {
        case 0: return endpointNumber
        case 1: return endpointNumber | 0x80
        default: return nil
        }
    }

    var endpointAddressDescription: String {
        guard let address = endpointAddress else {
            return "Unknown (direction \(direction))"
        }
        return String(format: "0x%02X", Int(address))
    }

    var directionDescription: String {
        switch direction {
        case 0: return "OUT"
        case 1: return "IN"
        case 2: return "Unknown"
        default: return "Unrecognised (\(direction))"
        }
    }

    var transferTypeDescription: String {
        switch transferType & 0x03 {
        case 0: return "Control"
        case 1: return "Isochronous"
        case 2: return "Bulk"
        case 3: return "Interrupt"
        default: return "Unknown"
        }
    }
}

struct Mbox2AudioInterfaceResult: Identifiable {
    let interfaceNumber: UInt16
    let isOpen: Bool
    let message: String

    var id: UInt16 { interfaceNumber }
}

struct Mbox2CooperativeInterfaceOpenResult: Identifiable {
    let interfaceNumber: UInt16
    let initialOpenSucceeded: Bool
    let observedAttemptingOpen: Bool
    let observedWasClosed: Bool
    let retryAttempted: Bool
    let retryOpenSucceeded: Bool
    let retentionObservationPerformed: Bool
    let observedAdditionalOpenAttempt: Bool
    let observedSeizeAttempt: Bool
    let message: String

    var id: UInt16 { interfaceNumber }

    var succeeded: Bool {
        initialOpenSucceeded || retryOpenSucceeded
    }
}

// IOMessage.h builds these with iokit_common_msg(), a macro Swift cannot import.
private let kMbox2ServiceIsAttemptingOpen: natural_t = 0xE0000101
private let kMbox2ServiceWasClosed: natural_t = 0xE0000110
// XNU IOService.h defines kIOServiceSeize as the low open-option bit.
private let kMbox2IOServiceSeizeOption: UInt = 0x1

private final class Mbox2USBInterfaceOpenObserver {
    private let queue = DispatchQueue(
        label: "com.mbox2resurrection.usb-open-observer"
    )
    private let attemptingOpen = DispatchSemaphore(value: 0)
    private let wasClosed = DispatchSemaphore(value: 0)
    private var observedSeizeAttempt = false
    private var notificationPort: IONotificationPortRef?
    private var notification: io_object_t = 0

    init(service: io_service_t) throws {
        guard let port = IONotificationPortCreate(kIOMainPortDefault) else {
            throw NSError(
                domain: "Mbox2USBService",
                code: Int(kIOReturnNoMemory),
                userInfo: [NSLocalizedDescriptionKey:
                    "Could not create an IOKit notification port."]
            )
        }
        notificationPort = port
        IONotificationPortSetDispatchQueue(port, queue)

        let result = IOServiceAddInterestNotification(
            port,
            service,
            kIOGeneralInterest,
            mbox2USBInterfaceOpenInterestCallback,
            Unmanaged.passUnretained(self).toOpaque(),
            &notification
        )
        guard result == kIOReturnSuccess else {
            IONotificationPortSetDispatchQueue(port, nil)
            IONotificationPortDestroy(port)
            notificationPort = nil
            throw NSError(
                domain: "Mbox2USBService",
                code: Int(result),
                userInfo: [NSLocalizedDescriptionKey:
                    "Could not observe ordinary USB interface open/close notifications (\(String(format: "0x%08X", UInt32(bitPattern: result))))."]
            )
        }
    }

    func waitForAttemptingOpen(timeout: TimeInterval) -> Bool {
        attemptingOpen.wait(timeout: .now() + timeout) == .success
    }

    func waitForWasClosed(timeout: TimeInterval) -> Bool {
        wasClosed.wait(timeout: .now() + timeout) == .success
    }

    var didObserveSeizeAttempt: Bool {
        queue.sync { observedSeizeAttempt }
    }

    fileprivate func receive(messageType: natural_t, openOptions: UInt) {
        if messageType == kMbox2ServiceIsAttemptingOpen {
            if (openOptions & kMbox2IOServiceSeizeOption) != 0 {
                observedSeizeAttempt = true
            }
            attemptingOpen.signal()
        } else if messageType == kMbox2ServiceWasClosed {
            wasClosed.signal()
        }
    }

    deinit {
        if notification != 0 {
            _ = IOObjectRelease(notification)
        }
        if let notificationPort {
            IONotificationPortSetDispatchQueue(notificationPort, nil)
            queue.sync {}
            IONotificationPortDestroy(notificationPort)
        }
    }
}

private func mbox2USBInterfaceOpenInterestCallback(
    _ refCon: UnsafeMutableRawPointer?,
    _ service: io_service_t,
    _ messageType: natural_t,
    _ messageArgument: UnsafeMutableRawPointer?
) {
    guard let refCon else { return }
    let observer = Unmanaged<Mbox2USBInterfaceOpenObserver>
        .fromOpaque(refCon)
        .takeUnretainedValue()
    let openOptions = messageArgument.map {
        UInt(bitPattern: UnsafeRawPointer($0))
    } ?? 0
    observer.receive(messageType: messageType, openOptions: openOptions)
}

struct Mbox2AudioInterfaceProbeResult: Identifiable {
    let interfaceNumber: UInt16
    let hostInterfaceOpenSucceeded: Bool
    let hostInterfaceDestroySucceeded: Bool
    let legacyInterfaceOpenSucceeded: Bool
    let legacyInterfaceCloseSucceeded: Bool
    let message: String

    var id: UInt16 { interfaceNumber }

    var succeeded: Bool {
        hostInterfaceOpenSucceeded &&
        hostInterfaceDestroySucceeded &&
        legacyInterfaceOpenSucceeded &&
        legacyInterfaceCloseSucceeded
    }
}

struct Mbox2ConfigurationTransitionResult {
    let beforeInterfaceNumbers: [UInt8]
    let afterInterfaceNumbers: [UInt8]
    let beforeChildCount: UInt32
    let afterChildCount: UInt32
    let elapsedMilliseconds: Double
}

struct Mbox2InterfaceRegistrySnapshot {
    let interfaceNumbers: [UInt8]
    let directInterfaceChildCount: UInt32
}

struct Mbox2FirmwareHandshakeResult {
    let attempts: Int
    let status: Int32
    let transferred: UInt32
    let response: UInt8
    let retryLimitReached: Bool
}

final class Mbox2USBService {
    private let expectedVendorID: UInt16 = 0x0DBA
    private let expectedProductID: UInt16 = 0x3000
    private let expectedInterfaceNumber: UInt16 = 6
    private let audioInterfaceNumbers: [UInt16] = [2, 4, 5]

    private var usbInterface: UnsafeMutableRawPointer?
    private var deviceInterface182: UnsafeMutableRawPointer?
    private var isDeviceInterface182Open = false
    private var audioInterfaces: [UInt16: UnsafeMutableRawPointer] = [:]

    private(set) var isInterface6Initialised = false

    private let deviceUserClientUUID =
        "9DC7B780-9EC0-11D4-A54F-000A27052861"

    private let interfaceUserClientUUID =
        "2D9786C6-9EF3-11D4-AD51-000A27052861"

    private let deviceInterface100UUID =
        "5C8187D0-9EF3-11D4-8B45-000A27052861"

    private let interfaceInterface500UUID =
        "6C0D38C3-B093-4EA7-809B-09FB5DDDAC16"

    // MARK: - Device Discovery

    func initialiseInterface6() throws -> Mbox2USBInterfaceInfo {
        close()

        let discoveryPath: String
        if try findAndOpenInterface6ViaHostServices() {
            discoveryPath = "IOUSBHostInterface / IOUSBLib"
        } else {
            try withMbox2Device { deviceService in
                try findAndOpenInterface6(on: deviceService)
            }
            discoveryPath = "legacy IOUSBDevice / IOUSBLib fallback"
        }

        return Mbox2USBInterfaceInfo(
            vendorID: expectedVendorID,
            productID: expectedProductID,
            interfaceNumber: expectedInterfaceNumber,
            discoveryPath: discoveryPath
        )
    }

    // MARK: - Device-Level Interface

    // Creates and retains the device interface without opening the device
    // or sending any USB requests.
    func prepareDeviceInterface182() throws {
        guard deviceInterface182 == nil else {
            return
        }

        try withMbox2Device { deviceService in
            var rawInterface: UnsafeMutableRawPointer?

            let result = Mbox2CreateUSBDeviceInterface182(
                deviceService,
                &rawInterface
            )

            guard result == kIOReturnSuccess else {
                throw systemError(
                    result,
                    description: "Could not create the USB device interface."
                )
            }

            guard let rawInterface else {
                throw serviceError(
                    "The USB device interface was created without a valid handle."
                )
            }

            deviceInterface182 = rawInterface
        }
    }

    // Opens the device using ordinary USBDeviceOpen.
    // This method is deliberately not called automatically.
    func openDeviceInterface182() throws {
        guard !isDeviceInterface182Open else {
            return
        }

        try prepareDeviceInterface182()

        guard let deviceInterface182 else {
            throw serviceError("The USB device interface is unavailable.")
        }

        let result = Mbox2OpenUSBDevice182(deviceInterface182)

        guard result == kIOReturnSuccess else {
            closeDeviceInterface182()
            throw systemError(
                result,
                description: "Could not open the Mbox 2 USB device."
            )
        }

        isDeviceInterface182Open = true
    }

    // Manual diagnostic only. Sends one original-driver handshake request.
    func performFirmwareHandshakeProbe() throws
        -> (status: Int32, transferred: UInt32, response: UInt8) {
        try openDeviceInterface182()
        defer { closeDeviceInterface182() }

        guard let deviceInterface182 else {
            throw serviceError("The USB device interface is unavailable.")
        }

        var response: UInt8 = 0
        var transferred: UInt32 = 0

        let result = withUnsafeMutableBytes(of: &response) { buffer -> Int32 in
            Mbox2DeviceRequestTO182(
                deviceInterface182,
                0xC0,       // Vendor-specific IN
                0x85,       // Original Mbox 2 handshake request
                0x0001,     // FirmwareHandshake(false): false + 1
                0x0001,
                1,
                buffer.baseAddress,
                300,        // No-data timeout, milliseconds
                1000,       // Completion timeout, milliseconds
                &transferred
            )
        }

        return (result, transferred, response)
    }

    // Manual diagnostic only. Reproduces the documented Mavericks
    // FirmwareHandshake(false) retry behaviour. Never called automatically.
    func performFirmwareHandshakePolling() throws
        -> Mbox2FirmwareHandshakeResult {

        try openDeviceInterface182()
        defer { closeDeviceInterface182() }

        guard let deviceInterface182 else {
            throw serviceError("The USB device interface is unavailable.")
        }

        let maximumAttempts = 31

        for attempt in 1...maximumAttempts {
            var response: UInt8 = 0
            var transferred: UInt32 = 0

            let result = withUnsafeMutableBytes(of: &response) { buffer -> Int32 in
                Mbox2DeviceRequestTO182(
                    deviceInterface182,
                    0xC0,
                    0x85,
                    0x0001,
                    0x0001,
                    1,
                    buffer.baseAddress,
                    1000,
                    1000,
                    &transferred
                )
            }

            let retryLimitReached =
                attempt == maximumAttempts &&
                result == kIOReturnSuccess &&
                transferred == 1 &&
                response == 1

            if result != kIOReturnSuccess ||
               transferred != 1 ||
               response != 1 ||
               retryLimitReached {
                return Mbox2FirmwareHandshakeResult(
                    attempts: attempt,
                    status: result,
                    transferred: transferred,
                    response: response,
                    retryLimitReached: retryLimitReached
                )
            }

            Thread.sleep(forTimeInterval: 0.3)
        }

        throw serviceError("Firmware handshake polling ended unexpectedly.")
    }

    // Manual diagnostic only. Sends one original-driver handshake request
    // through the already-open interface-6 handle and pipe zero. Unlike
    // performFirmwareHandshakeProbe(), this does not open USBDeviceInterface.
    // It is deliberately never called automatically and does not poll.
    func performInterface6FirmwareHandshakeProbe() throws
        -> (
            status: Int32,
            transferred: UInt32,
            response: UInt8,
            elapsedMilliseconds: Double
        ) {
        guard isInterface6Initialised,
              let usbInterface else {
            throw serviceError(
                "Interface 6 must be initialised and open before this probe."
            )
        }

        var response: UInt8 = 0
        var transferred: UInt32 = 0
        let startedAt = ProcessInfo.processInfo.systemUptime

        let result = withUnsafeMutableBytes(of: &response) { buffer -> Int32 in
            guard let baseAddress = buffer.baseAddress else {
                return kIOReturnBadArgument
            }

            return Mbox2InterfaceControlRequestTO500(
                usbInterface,
                0xC0,       // Vendor-specific IN, device recipient.
                0x85,       // Original Mbox 2 handshake request.
                0x0001,     // FirmwareHandshake(false): false + 1.
                0x0001,
                1,
                baseAddress,
                300,        // No-data timeout, milliseconds.
                1000,       // Completion timeout, milliseconds.
                &transferred
            )
        }

        let elapsedMilliseconds =
            (ProcessInfo.processInfo.systemUptime - startedAt) * 1000.0

        return (result, transferred, response, elapsedMilliseconds)
    }

    // One-shot read of the Linux ALSA boot-status form of the request.
    // This is deliberately separate from the original Mac driver's one-byte,
    // wIndex=1 request: Linux uses wIndex=0 and an 18-byte response.
    func performInterface6LinuxBootStatusProbe() throws
        -> (
            status: Int32,
            transferred: UInt32,
            response: [UInt8],
            elapsedMilliseconds: Double
        ) {
        guard isInterface6Initialised,
              let usbInterface else {
            throw serviceError(
                "Interface 6 must be initialised and open before this probe."
            )
        }

        var response = [UInt8](repeating: 0, count: 18)
        var transferred: UInt32 = 0
        let startedAt = ProcessInfo.processInfo.systemUptime

        let result = response.withUnsafeMutableBufferPointer { buffer -> Int32 in
            guard let baseAddress = buffer.baseAddress else {
                return kIOReturnBadArgument
            }

            return Mbox2InterfaceControlRequestTO500(
                usbInterface,
                0xC0,       // Vendor-specific IN, device recipient.
                0x85,       // Mbox 2 boot-status request.
                0x0001,
                0x0000,     // Linux boot-status form: device recipient, index zero.
                18,
                UnsafeMutableRawPointer(baseAddress),
                300,
                1000,
                &transferred
            )
        }

        let elapsedMilliseconds =
            (ProcessInfo.processInfo.systemUptime - startedAt) * 1000.0

        return (result, transferred, response, elapsedMilliseconds)
    }

    // A bounded post-handoff ownership probe. Each audio interface is
    // opened with ordinary USBInterfaceOpen and immediately closed; no pipe
    // is obtained, no alternate setting is selected, and no USB transfer is
    // submitted. This is intended to be run only after the explicit no-match
    // configuration handoff has succeeded.
    func probeAudioInterfaceOpenClose()
        throws -> [Mbox2AudioInterfaceProbeResult] {
        closeAudioInterfaces()

        var results: [Mbox2AudioInterfaceProbeResult] = []

        // Test each interface in order. The modern IOUSBHostInterface object
        // is the required foundation for the new pipe transport, so test it
        // first. Then independently test the legacy IOUSBLib open/close path.
        for interfaceNumber in audioInterfaceNumbers {
            var hostOpenSucceeded = false
            var hostDestroySucceeded = false
            var legacyOpenSucceeded = false
            var legacyCloseSucceeded = false
            var messages: [String] = []

            do {
                try withMbox2HostInterface(interfaceNumber: interfaceNumber) { service in
                    let hostInterface = try IOUSBHostInterface(
                        __ioService: service,
                        options: IOUSBHostObjectInitOptions(rawValue: 0),
                        queue: nil,
                        interestHandler: nil
                    )
                    hostOpenSucceeded = true
                    hostInterface.destroy()
                    hostDestroySucceeded = true
                }
                messages.append("Modern IOUSBHostInterface open/destroy succeeded.")
            } catch {
                messages.append("Modern IOUSBHostInterface access failed: \(error.localizedDescription)")
            }

            do {
                try withMbox2Device { deviceService in
                    try withInterfaceIterator(on: deviceService) { interfaceService in
                        guard numberProperty(
                            "bInterfaceNumber",
                            from: interfaceService
                        ) == interfaceNumber else {
                            return false
                        }

                        let rawInterface = try createAndOpenInterface(
                            interfaceService,
                            interfaceNumber: interfaceNumber
                        )
                        legacyOpenSucceeded = true
                        let closeStatus = Mbox2CloseUSBInterface(rawInterface)
                        _ = Mbox2ReleaseUSBInterface(rawInterface)

                        if closeStatus == kIOReturnSuccess {
                            legacyCloseSucceeded = true
                        } else {
                            throw systemError(
                                closeStatus,
                                description: "Ordinary IOUSBLib close failed for interface \(interfaceNumber)."
                            )
                        }
                        return true
                    }
                }
                if !legacyOpenSucceeded {
                    messages.append("No legacy IOUSBLib interface service was available.")
                } else {
                    messages.append("Legacy IOUSBLib ordinary open/close succeeded.")
                }
            } catch {
                messages.append("Legacy IOUSBLib access failed: \(error.localizedDescription)")
            }

            results.append(
                Mbox2AudioInterfaceProbeResult(
                    interfaceNumber: interfaceNumber,
                    hostInterfaceOpenSucceeded: hostOpenSucceeded,
                    hostInterfaceDestroySucceeded: hostDestroySucceeded,
                    legacyInterfaceOpenSucceeded: legacyOpenSucceeded,
                    legacyInterfaceCloseSucceeded: legacyCloseSucceeded,
                    message: messages.joined(separator: " ")
                )
            )

            guard hostOpenSucceeded && hostDestroySucceeded &&
                  legacyOpenSucceeded && legacyCloseSucceeded else {
                break
            }
        }

        return results
    }

    // Cooperative ordinary-open experiment. A normal IOKit open broadcasts
    // kIOMessageServiceIsAttemptingOpen before it checks exclusive ownership.
    // If the current owner voluntarily closes, interested clients receive
    // kIOMessageServiceWasClosed. We retry exactly once only after observing it.
    // No seize/capture option or configuration/alternate-setting change is used.
    func probeCooperativeAudioInterfaceOpen()
        throws -> [Mbox2CooperativeInterfaceOpenResult] {
        closeAudioInterfaces()

        var results: [Mbox2CooperativeInterfaceOpenResult] = []

        for interfaceNumber in audioInterfaceNumbers {
            var initialOpenSucceeded = false
            var observedAttemptingOpen = false
            var observedWasClosed = false
            var retryAttempted = false
            var retryOpenSucceeded = false
            var retentionObservationPerformed = false
            var observedAdditionalOpenAttempt = false
            var observedSeizeAttempt = false
            var message = ""

            try withMbox2HostInterface(interfaceNumber: interfaceNumber) { service in
                let observer = try Mbox2USBInterfaceOpenObserver(service: service)

                do {
                    let hostInterface = try IOUSBHostInterface(
                        __ioService: service,
                        options: IOUSBHostObjectInitOptions(rawValue: 0),
                        queue: nil,
                        interestHandler: nil
                    )
                    initialOpenSucceeded = true
                    observedAttemptingOpen =
                        observer.waitForAttemptingOpen(timeout: 0.25)
                    observedWasClosed =
                        observer.waitForWasClosed(timeout: 0.1)
                    if observedAttemptingOpen {
                        retentionObservationPerformed = true
                        observedAdditionalOpenAttempt =
                            observer.waitForAttemptingOpen(timeout: 0.5)
                    }
                    hostInterface.destroy()
                    if observedAdditionalOpenAttempt {
                        message = "Ordinary open succeeded; another service open attempt arrived while the handle was held for 500 ms, then the test handle was destroyed."
                    } else if retentionObservationPerformed && observedWasClosed {
                        message = "Ordinary open succeeded after a WasClosed notification; no additional open attempt arrived during the 500 ms observation window."
                    } else if retentionObservationPerformed {
                        message = "Ordinary IOUSBHostInterface open succeeded; no additional open attempt arrived during the 500 ms observation window."
                    } else {
                        message = "Ordinary open succeeded, but the AttemptingOpen notification was not observed; no retention observation was performed."
                    }
                } catch {
                    observedAttemptingOpen =
                        observer.waitForAttemptingOpen(timeout: 0.5)

                    observedWasClosed =
                        observer.waitForWasClosed(timeout: 1.0)

                    if observedWasClosed {
                        retryAttempted = true
                        do {
                            let hostInterface = try IOUSBHostInterface(
                                __ioService: service,
                                options: IOUSBHostObjectInitOptions(rawValue: 0),
                                queue: nil,
                                interestHandler: nil
                            )
                            retryOpenSucceeded = true
                            let retryAttemptObserved = observedAttemptingOpen &&
                                observer.waitForAttemptingOpen(timeout: 0.25)
                            if retryAttemptObserved {
                                retentionObservationPerformed = true
                                observedAdditionalOpenAttempt =
                                    observer.waitForAttemptingOpen(timeout: 0.5)
                            }
                            hostInterface.destroy()
                            if observedAdditionalOpenAttempt {
                                message = "Initial ordinary open failed; service sent WasClosed; retry succeeded; another service open attempt arrived during the 500 ms hold."
                            } else if retentionObservationPerformed {
                                message = "Initial ordinary open failed; service sent WasClosed; retry succeeded; no additional open attempt arrived during the 500 ms hold."
                            } else {
                                message = "Initial ordinary open failed; service sent WasClosed; retry succeeded, but the retry AttemptingOpen notification was not observed so no retention observation was performed."
                            }
                        } catch {
                            message = "IOKit reported WasClosed after the ordinary open attempt, but the single retry failed: \(error.localizedDescription)"
                        }
                    } else if observedAttemptingOpen {
                        message = "Ordinary open attempt was observed, but no WasClosed notification arrived within the bounded wait. No retry or escalation was attempted."
                    } else {
                        message = "Ordinary open failed and no attempting-open notification was observed. No retry or escalation was attempted: \(error.localizedDescription)"
                    }
                }

                observedSeizeAttempt = observer.didObserveSeizeAttempt
                if observedSeizeAttempt {
                    message += " A separate client also attempted an open carrying kIOServiceSeize (0x1); this diagnostic used options=0 and did not seize."
                }
            }

            let result = Mbox2CooperativeInterfaceOpenResult(
                interfaceNumber: interfaceNumber,
                initialOpenSucceeded: initialOpenSucceeded,
                observedAttemptingOpen: observedAttemptingOpen,
                observedWasClosed: observedWasClosed,
                retryAttempted: retryAttempted,
                retryOpenSucceeded: retryOpenSucceeded,
                retentionObservationPerformed: retentionObservationPerformed,
                observedAdditionalOpenAttempt: observedAdditionalOpenAttempt,
                observedSeizeAttempt: observedSeizeAttempt,
                message: message
            )
            results.append(result)

            guard result.succeeded else {
                break
            }
        }

        return results
    }

    // MARK: - Audio Interface Initialisation

    func initialiseAudioInterfaces() throws -> [Mbox2AudioInterfaceResult] {
        closeAudioInterfaces()

        do {
            return try withMbox2Device { deviceService in
                try findAndOpenAudioInterfaces(on: deviceService)
            }
        } catch {
            closeAudioInterfaces()
            throw error
        }
    }

    private func withMbox2HostInterface<T>(
        interfaceNumber: UInt16,
        _ operation: (io_service_t) throws -> T
    ) throws -> T {
        guard let matching = IOServiceMatching("IOUSBHostInterface") else {
            throw serviceError(
                "Could not create modern USB interface matching dictionary."
            )
        }

        var iterator: io_iterator_t = 0
        let result = IOServiceGetMatchingServices(
            kIOMainPortDefault,
            matching,
            &iterator
        )
        guard result == KERN_SUCCESS else {
            throw systemError(
                result,
                description: "Could not enumerate modern USB interface services."
            )
        }

        defer {
            _ = IOObjectRelease(iterator)
        }

        while true {
            let service = IOIteratorNext(iterator)
            if service == 0 {
                break
            }

            defer {
                _ = IOObjectRelease(service)
            }

            guard
                numberProperty("idVendor", from: service) == expectedVendorID,
                numberProperty("idProduct", from: service) == expectedProductID,
                numberProperty("bConfigurationValue", from: service) == 1,
                numberProperty("bInterfaceNumber", from: service) == interfaceNumber
            else {
                continue
            }

            return try operation(service)
        }

        throw serviceError(
            "Modern IOUSBHostInterface service for Mbox 2 interface \(interfaceNumber) was not found."
        )
    }

    private func withMbox2Device<T>(
        _ operation: (io_service_t) throws -> T
    ) throws -> T {
        guard let matching = IOServiceMatching("IOUSBDevice") else {
            throw serviceError(
                "Could not create USB device matching dictionary."
            )
        }

        var deviceIterator: io_iterator_t = 0

        let matchingResult = IOServiceGetMatchingServices(
            kIOMainPortDefault,
            matching,
            &deviceIterator
        )

        guard matchingResult == KERN_SUCCESS else {
            throw systemError(
                matchingResult,
                description: "Could not search for USB devices."
            )
        }

        defer {
            _ = IOObjectRelease(deviceIterator)
        }

        while true {
            let deviceService = IOIteratorNext(deviceIterator)

            if deviceService == 0 {
                break
            }

            defer {
                _ = IOObjectRelease(deviceService)
            }

            guard
                numberProperty("idVendor", from: deviceService)
                    == expectedVendorID,
                numberProperty("idProduct", from: deviceService)
                    == expectedProductID
            else {
                continue
            }

            return try operation(deviceService)
        }

        throw serviceError(
            "Digidesign Mbox 2 was not found. Check that it is connected."
        )
    }

    // Read-only presence check. Enumerates the registered IOUSBHostDevice
    // services and matches the target VID/PID without opening a client or
    // sending any USB request.
    func checkDevicePresence() throws {
        try withMbox2HostDevice { _ in () }
    }

    // Read-only ownership check: create an ordinary IOUSBHostDevice client
    // with options=none, then immediately destroy it. This does not capture
    // the device, send a USB request, or change its configuration.
    func probeIOUSBHostDeviceAccess() throws {
        try withMbox2HostDevice { service in
            let hostDevice = try IOUSBHostDevice(
                __ioService: service,
                options: IOUSBHostObjectInitOptions(rawValue: 0),
                queue: nil,
                interestHandler: nil
            )

            hostDevice.destroy()
        }
    }



    // Read-only registry refresh. This does not create a USB client, send a
    // USB request, or change configuration. It can be used after the
    // no-match handoff to check whether child interface services appeared
    // after the immediate post-configuration snapshot.
    func inspectDirectInterfaceChildren()
        throws -> Mbox2InterfaceRegistrySnapshot {
        try withMbox2HostDevice { service in
            var interfaceMask: UInt32 = 0
            var childCount: UInt32 = 0
            let status = Mbox2ReadMbox2DirectInterfaceSnapshot(
                service,
                &interfaceMask,
                &childCount
            )
            guard status == kIOReturnSuccess else {
                throw systemError(
                    status,
                    description: "Could not read the direct Mbox 2 interface-child registry snapshot."
                )
            }
            return Mbox2InterfaceRegistrySnapshot(
                interfaceNumbers: interfaceNumbers(from: interfaceMask),
                directInterfaceChildCount: childCount
            )
        }
    }

    // State-changing diagnostic only. The caller must obtain explicit user
    // confirmation before invoking this method. It closes this service's
    // existing interface clients, selects configuration 1 with interface
    // matching disabled, and records direct IOUSBHostInterface children.
    // It does not open any replacement interface or start transfers.
    func performNoMatchConfigurationHandoff()
        throws -> Mbox2ConfigurationTransitionResult {
        try performConfigurationTransition(matchInterfaces: false)
    }

    // Separate, explicitly approved operation to return configuration 1 to
    // normal macOS interface matching after a no-match experiment.
    func restoreNormalInterfaceMatching()
        throws -> Mbox2ConfigurationTransitionResult {
        try performConfigurationTransition(matchInterfaces: true)
    }

    private func performConfigurationTransition(
        matchInterfaces: Bool
    ) throws -> Mbox2ConfigurationTransitionResult {
        close()

        return try withMbox2HostDevice { service in
            var beforeMask: UInt32 = 0
            var beforeCount: UInt32 = 0
            var afterMask: UInt32 = 0
            var afterCount: UInt32 = 0
            var stage: UInt32 = 0
            let startedAt = ProcessInfo.processInfo.systemUptime

            let status = Mbox2ConfigureMbox2Configuration(
                service,
                matchInterfaces ? 1 : 0,
                &beforeMask,
                &beforeCount,
                &afterMask,
                &afterCount,
                &stage
            )

            let elapsedMilliseconds =
                (ProcessInfo.processInfo.systemUptime - startedAt) * 1000.0

            guard status == kIOReturnSuccess else {
                let stageDescription: String
                switch stage {
                case 1: stageDescription = "reading the pre-change interface snapshot"
                case 2: stageDescription = "opening an ordinary IOUSBHostDevice session"
                case 3: stageDescription = "selecting configuration 1"
                case 4: stageDescription = "reading the post-change interface snapshot"
                default: stageDescription = "an unknown configuration stage"
                }

                throw systemError(
                    status,
                    description: "The configuration transition failed while \(stageDescription). No seize/capture fallback was attempted."
                )
            }

            return Mbox2ConfigurationTransitionResult(
                beforeInterfaceNumbers: interfaceNumbers(from: beforeMask),
                afterInterfaceNumbers: interfaceNumbers(from: afterMask),
                beforeChildCount: beforeCount,
                afterChildCount: afterCount,
                elapsedMilliseconds: elapsedMilliseconds
            )
        }
    }

    private func interfaceNumbers(from mask: UInt32) -> [UInt8] {
        (0..<32).compactMap { bit in
            (mask & (1 << UInt32(bit))) != 0 ? UInt8(bit) : nil
        }
    }

    private func withMbox2HostDevice<T>(
        _ operation: (io_service_t) throws -> T
    ) throws -> T {
        guard let matching = IOServiceMatching("IOUSBHostDevice") else {
            throw serviceError(
                "Could not create IOUSBHostDevice matching dictionary."
            )
        }

        var iterator: io_iterator_t = 0
        let result = IOServiceGetMatchingServices(
            kIOMainPortDefault,
            matching,
            &iterator
        )

        guard result == KERN_SUCCESS else {
            throw systemError(
                result,
                description: "Could not search IOUSBHostDevice services."
            )
        }

        defer {
            _ = IOObjectRelease(iterator)
        }

        while true {
            let service = IOIteratorNext(iterator)
            if service == 0 {
                break
            }

            defer {
                _ = IOObjectRelease(service)
            }

            guard
                numberProperty("idVendor", from: service) == expectedVendorID,
                numberProperty("idProduct", from: service) == expectedProductID
            else {
                continue
            }

            return try operation(service)
        }

        throw serviceError(
            "The Mbox 2 IOUSBHostDevice service was not found."
        )
    }

    // MARK: - Interface 6

    // Prefer the modern IOUSBHostInterface registry service, but deliberately
    // obtain the legacy IOUSBLib interface through its published IOCFPlugInTypes
    // mapping. This avoids creating an IOUSBHostInterface client for this
    // interface-6 path and does not require a legacy IOUSBDevice service or
    // device-level interface iterator. Only interface 6 is opened here.
    private func findAndOpenInterface6ViaHostServices() throws -> Bool {
        guard let matching = IOServiceMatching("IOUSBHostInterface") else {
            throw serviceError(
                "Could not create modern USB interface matching dictionary."
            )
        }

        var iterator: io_iterator_t = 0
        let result = IOServiceGetMatchingServices(
            kIOMainPortDefault,
            matching,
            &iterator
        )

        guard result == KERN_SUCCESS else {
            throw systemError(
                result,
                description: "Could not search modern USB interface services."
            )
        }

        defer {
            _ = IOObjectRelease(iterator)
        }

        while true {
            let service = IOIteratorNext(iterator)
            if service == 0 {
                break
            }

            defer {
                _ = IOObjectRelease(service)
            }

            guard
                numberProperty("idVendor", from: service) == expectedVendorID,
                numberProperty("idProduct", from: service) == expectedProductID,
                numberProperty("bConfigurationValue", from: service) == 1,
                numberProperty("bInterfaceNumber", from: service)
                    == expectedInterfaceNumber
            else {
                continue
            }

            let rawInterface = try createAndOpenInterface(
                service,
                interfaceNumber: expectedInterfaceNumber
            )

            usbInterface = rawInterface
            isInterface6Initialised = true
            return true
        }

        return false
    }

    private func findAndOpenInterface6(
        on deviceService: io_service_t
    ) throws {
        try withInterfaceIterator(on: deviceService) { interfaceService in
            guard numberProperty(
                "bInterfaceNumber",
                from: interfaceService
            ) == expectedInterfaceNumber else {
                return false
            }

            let rawInterface = try createAndOpenInterface(
                interfaceService,
                interfaceNumber: expectedInterfaceNumber
            )

            usbInterface = rawInterface
            isInterface6Initialised = true
            return true
        }

        if !isInterface6Initialised {
            throw serviceError(
                "The Mbox 2 was found, but interface 6 was not present."
            )
        }
    }

    // MARK: - Audio Interfaces 2, 4 and 5

    private func findAndOpenAudioInterfaces(
        on deviceService: io_service_t
    ) throws -> [Mbox2AudioInterfaceResult] {
        var results: [UInt16: Mbox2AudioInterfaceResult] = [:]

        try withInterfaceIterator(on: deviceService) { interfaceService in
            guard let interfaceNumber = numberProperty(
                "bInterfaceNumber",
                from: interfaceService
            ),
            audioInterfaceNumbers.contains(interfaceNumber) else {
                return false
            }

            guard results[interfaceNumber] == nil else {
                return false
            }

            do {
                let rawInterface = try createAndOpenInterface(
                    interfaceService,
                    interfaceNumber: interfaceNumber
                )

                audioInterfaces[interfaceNumber] = rawInterface

                results[interfaceNumber] = Mbox2AudioInterfaceResult(
                    interfaceNumber: interfaceNumber,
                    isOpen: true,
                    message: "Successfully opened."
                )
            } catch {
                results[interfaceNumber] = Mbox2AudioInterfaceResult(
                    interfaceNumber: interfaceNumber,
                    isOpen: false,
                    message: error.localizedDescription
                )
            }

            return false
        }

        for number in audioInterfaceNumbers where results[number] == nil {
            results[number] = Mbox2AudioInterfaceResult(
                interfaceNumber: number,
                isOpen: false,
                message: "Interface was not found."
            )
        }

        return audioInterfaceNumbers.compactMap { results[$0] }
    }

    // MARK: - Interface Enumeration

    private func withInterfaceIterator(
        on deviceService: io_service_t,
        _ operation: (io_service_t) throws -> Bool
    ) throws {
        var rawDeviceInterface: UnsafeMutableRawPointer?

        let queryResult = Mbox2CreateUSBInterface(
            deviceService,
            deviceUserClientUUID as CFString,
            deviceInterface100UUID as CFString,
            &rawDeviceInterface
        )

        guard queryResult == 0,
              let rawDeviceInterface else {
            throw serviceError(
                "Could not obtain the USB device interface. QueryInterface returned \(queryResult) (\(hexadecimalCode(queryResult)))."
            )
        }

        defer {
            _ = Mbox2ReleaseUSBDeviceInterface(rawDeviceInterface)
        }

        var interfaceIterator: io_iterator_t = 0

        let iteratorResult = Mbox2CreateInterfaceIterator(
            rawDeviceInterface,
            &interfaceIterator
        )

        guard iteratorResult == kIOReturnSuccess else {
            throw systemError(
                iteratorResult,
                description: "Could not enumerate the Mbox 2 interfaces."
            )
        }

        defer {
            _ = IOObjectRelease(interfaceIterator)
        }

        while true {
            let interfaceService = IOIteratorNext(interfaceIterator)

            if interfaceService == 0 {
                break
            }

            defer {
                _ = IOObjectRelease(interfaceService)
            }

            if try operation(interfaceService) {
                return
            }
        }
    }

    // MARK: - Open Interface

    private func createAndOpenInterface(
        _ service: io_service_t,
        interfaceNumber: UInt16
    ) throws -> UnsafeMutableRawPointer {
        var rawInterface: UnsafeMutableRawPointer?

        let queryResult = Mbox2CreateUSBInterface(
            service,
            interfaceUserClientUUID as CFString,
            interfaceInterface500UUID as CFString,
            &rawInterface
        )

        guard queryResult == 0,
              let rawInterface else {
            throw serviceError(
                "Could not obtain IOUSBInterfaceInterface500 for interface \(interfaceNumber). QueryInterface returned \(queryResult) (\(hexadecimalCode(queryResult)))."
            )
        }

        let openResult = Mbox2OpenUSBInterface(rawInterface)

        guard openResult == kIOReturnSuccess else {
            _ = Mbox2ReleaseUSBInterface(rawInterface)

            throw systemError(
                openResult,
                description: "Could not open USB interface \(interfaceNumber). Another service or application may already own it."
            )
        }

        return rawInterface
    }

    // MARK: - Interface 6 Pipe Inspection

    func inspectInterface6Pipes() throws -> [Mbox2USBPipeInfo] {
        guard isInterface6Initialised,
              let usbInterface else {
            throw serviceError(
                "Interface 6 must be initialised before inspecting its pipes."
            )
        }

        var endpointCount: UInt8 = 0

        let countResult = Mbox2GetNumEndpoints(
            usbInterface,
            &endpointCount
        )

        guard countResult == kIOReturnSuccess else {
            throw systemError(
                countResult,
                description: "Could not read the number of interface 6 endpoints."
            )
        }

        var pipes: [Mbox2USBPipeInfo] = []

        guard endpointCount > 0 else {
            return pipes
        }

        for pipeReference in UInt8(1)...endpointCount {
            var direction: UInt8 = 0
            var endpointNumber: UInt8 = 0
            var transferType: UInt8 = 0
            var maxPacketSize: UInt16 = 0
            var interval: UInt8 = 0

            let propertiesResult = Mbox2GetPipeProperties(
                usbInterface,
                pipeReference,
                &direction,
                &endpointNumber,
                &transferType,
                &maxPacketSize,
                &interval
            )

            guard propertiesResult == kIOReturnSuccess else {
                throw systemError(
                    propertiesResult,
                    description: "Could not read properties for interface 6 pipe \(pipeReference)."
                )
            }

            pipes.append(
                Mbox2USBPipeInfo(
                    pipeReference: pipeReference,
                    direction: direction,
                    endpointNumber: endpointNumber,
                    transferType: transferType,
                    maxPacketSize: maxPacketSize,
                    interval: interval
                )
            )
        }

        return pipes
    }

    // MARK: - Controlled USB Bulk Transfers

    func writeBulkData(
        to pipe: Mbox2USBPipeInfo,
        data: Data,
        timeoutMilliseconds: UInt32 = 1000
    ) throws -> Int {
        guard isInterface6Initialised,
              let usbInterface else {
            throw serviceError("Interface 6 is not initialised.")
        }

        guard !data.isEmpty, data.count <= 4096 else {
            throw serviceError(
                "Bulk OUT data must contain between 1 and 4096 bytes."
            )
        }

        guard (1...10000).contains(timeoutMilliseconds) else {
            throw serviceError(
                "USB timeout must be between 1 and 10000 milliseconds."
            )
        }

        let currentPipes = try inspectInterface6Pipes()

        guard let currentPipe = currentPipes.first(
            where: { $0.pipeReference == pipe.pipeReference }
        ),
        currentPipe.direction == 0,
        (currentPipe.transferType & 0x03) == 2,
        currentPipe.maxPacketSize > 0 else {
            throw serviceError(
                "The selected pipe is not a valid bulk OUT endpoint."
            )
        }

        var transferred: UInt32 = 0

        let result = data.withUnsafeBytes { buffer -> Int32 in
            guard let baseAddress = buffer.baseAddress else {
                return kIOReturnBadArgument
            }

            return Mbox2WriteBulkPipe(
                usbInterface,
                currentPipe.pipeReference,
                baseAddress,
                UInt32(buffer.count),
                timeoutMilliseconds,
                &transferred
            )
        }

        guard result == kIOReturnSuccess else {
            throw systemError(
                result,
                description: "USB bulk OUT transfer failed."
            )
        }

        return Int(transferred)
    }

    func readBulkData(
        from pipe: Mbox2USBPipeInfo,
        maximumBytes: Int = 64,
        timeoutMilliseconds: UInt32 = 1000
    ) throws -> Data {
        guard isInterface6Initialised,
              let usbInterface else {
            throw serviceError("Interface 6 is not initialised.")
        }

        guard (1...4096).contains(maximumBytes) else {
            throw serviceError(
                "Bulk IN capacity must be between 1 and 4096 bytes."
            )
        }

        guard (1...10000).contains(timeoutMilliseconds) else {
            throw serviceError(
                "USB timeout must be between 1 and 10000 milliseconds."
            )
        }

        let currentPipes = try inspectInterface6Pipes()

        guard let currentPipe = currentPipes.first(
            where: { $0.pipeReference == pipe.pipeReference }
        ),
        currentPipe.direction == 1,
        (currentPipe.transferType & 0x03) == 2,
        currentPipe.maxPacketSize > 0 else {
            throw serviceError(
                "The selected pipe is not a valid bulk IN endpoint."
            )
        }

        var data = Data(count: maximumBytes)
        var transferred: UInt32 = 0

        let result = data.withUnsafeMutableBytes { buffer -> Int32 in
            guard let baseAddress = buffer.baseAddress else {
                return kIOReturnBadArgument
            }

            return Mbox2ReadBulkPipe(
                usbInterface,
                currentPipe.pipeReference,
                baseAddress,
                UInt32(buffer.count),
                timeoutMilliseconds,
                &transferred
            )
        }

        guard result == kIOReturnSuccess else {
            throw systemError(
                result,
                description: "USB bulk IN transfer failed."
            )
        }

        guard transferred <= UInt32(maximumBytes) else {
            throw serviceError(
                "USB returned an invalid transferred-byte count."
            )
        }

        data.count = Int(transferred)
        return data
    }

    // MARK: - Cleanup

    func closeAudioInterfaces() {
        for (_, interface) in audioInterfaces {
            _ = Mbox2CloseUSBInterface(interface)
            _ = Mbox2ReleaseUSBInterface(interface)
        }

        audioInterfaces.removeAll()
    }

    func closeDeviceInterface182() {
        if let deviceInterface182 {
            if isDeviceInterface182Open {
                _ = Mbox2CloseUSBDevice182(deviceInterface182)
            }
            _ = Mbox2ReleaseUSBDeviceInterface182(deviceInterface182)
        }

        deviceInterface182 = nil
        isDeviceInterface182Open = false
    }

    func close() {
        closeAudioInterfaces()

        if let usbInterface {
            _ = Mbox2CloseUSBInterface(usbInterface)
            _ = Mbox2ReleaseUSBInterface(usbInterface)
        }

        usbInterface = nil

        closeDeviceInterface182()

        isInterface6Initialised = false
    }

    // MARK: - Registry Properties

    private func numberProperty(
        _ key: String,
        from service: io_service_t
    ) -> UInt16? {
        guard let property = IORegistryEntryCreateCFProperty(
            service,
            key as CFString,
            kCFAllocatorDefault,
            0
        )?.takeRetainedValue() as? NSNumber else {
            return nil
        }

        return property.uint16Value
    }

    // MARK: - Errors

    private func hexadecimalCode(_ code: Int32) -> String {
        let value = String(
            UInt32(bitPattern: code),
            radix: 16,
            uppercase: true
        )
        return "0x" + String(repeating: "0", count: max(0, 8 - value.count)) + value
    }

    private func systemError(
        _ code: Int32,
        description: String
    ) -> NSError {
        NSError(
            domain: NSMachErrorDomain,
            code: Int(code),
            userInfo: [
                NSLocalizedDescriptionKey:
                    "\(description)\nReturn code: \(code) (\(hexadecimalCode(code)))"
            ]
        )
    }

    private func serviceError(_ description: String) -> NSError {
        NSError(
            domain: "org.mbox2control.usb",
            code: 1,
            userInfo: [
                NSLocalizedDescriptionKey: description
            ]
        )
    }
}
