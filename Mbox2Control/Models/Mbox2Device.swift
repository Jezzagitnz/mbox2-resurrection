import Foundation
import Observation

struct Mbox2Identity {
    let name = "Digidesign Mbox 2"
    let usbVendorID: UInt16 = 0x0DBA
    let usbProductID: UInt16 = 0x3000
}

enum Mbox2ConnectionState: String {
    case notDetected = "Not detected"
    case detected = "Detected"
    case unavailable = "Unavailable"
}

enum Mbox2USBState: String {
    case unknown = "Not checked"
    case interfaceInitialised = "Interface 6 initialised"
    case communicating = "Communicating"
    case notCommunicating = "Not communicating"
}

enum Mbox2DriverState: String {
    case notInstalled = "Not installed"
    case installed = "Installed"
    case inactive = "Inactive"
    case unknown = "Unknown"
}

enum Mbox2SPDIFState: String {
    case unknown = "Unknown"
    case locked = "Locked"
    case unlocked = "Unlocked"
    case unavailable = "Unavailable"
}

enum Mbox2FirmwareState: String {
    case notQueried = "Not queried"
    case available = "Available"
    case unavailable = "Unavailable"
}

enum Mbox2SampleRate: String, CaseIterable {
    case rate44100 = "44.1 kHz"
    case rate48000 = "48 kHz"
}

enum Mbox2BitDepth: String, CaseIterable {
    case bit16 = "16-bit"
    case bit24 = "24-bit"
}

enum Mbox2ClockSource: String, CaseIterable {
    case internalClock = "Internal"
    case spdif = "S/PDIF"
}

@Observable
@MainActor
final class Mbox2Device {

    let identity = Mbox2Identity()

    private let usbService = Mbox2USBService()

    var connectionState: Mbox2ConnectionState = .notDetected
    var usbState: Mbox2USBState = .unknown
    var usbCheckMessage = "USB check has not been run."
    var deviceInterfaceMessage = "Device-level open test has not been run."

    var interface6Pipes: [Mbox2USBPipeInfo] = []
    var pipeInspectionMessage = "Pipe inspection has not been run."
    var bulkReadMessage = "Bulk IN test has not been run."

    var audioInterfaceResults: [Mbox2AudioInterfaceResult] = []
    var audioInterfaceMessage = "Audio interface inspection has not been run."

    var driverState: Mbox2DriverState = .notInstalled
    var spdifState: Mbox2SPDIFState = .unknown
    var firmwareState: Mbox2FirmwareState = .notQueried
    var firmwareVersion: String?

    var selectedSampleRate: Mbox2SampleRate = .rate44100
    var selectedBitDepth: Mbox2BitDepth = .bit24
    var selectedClockSource: Mbox2ClockSource = .internalClock

    init() {}

    func checkUSBConnection() {
        connectionState = .unavailable
        usbState = .unknown

        interface6Pipes = []
        pipeInspectionMessage = "Run pipe inspection after initialising interface 6."

        audioInterfaceResults = []
        audioInterfaceMessage = "Initialise interface 6 before opening audio interfaces."

        usbCheckMessage = "Checking for Mbox 2 interface 6..."

        do {
            let interfaceInfo = try usbService.initialiseInterface6()

            connectionState = .detected
            usbState = .interfaceInitialised
            usbCheckMessage =
                "Mbox 2 interface 6 was successfully initialised via " +
                interfaceInfo.discoveryPath + "."

        } catch {
            connectionState = .unavailable
            usbState = .notCommunicating
            usbCheckMessage = error.localizedDescription
        }
    }

    var interface6HandshakeMessage = "Interface-6 handshake test has not been run."
    var interface6HandshakeInProgress = false
    var linuxBootStatusMessage = "Linux boot-status probe has not been run."
    var linuxBootStatusInProgress = false
    var hostDeviceAccessMessage = "IOUSBHostDevice access check has not been run."
    var hostDeviceAccessInProgress = false

    // Sends exactly one original vendor request through the already-open
    // interface-6 handle. It does not open the device object, poll, reset,
    // change configuration, or open audio interfaces 2, 4 or 5.
    func testInterface6FirmwareHandshake() {
        guard !interface6HandshakeInProgress else { return }
        guard usbState == .interfaceInitialised ||
              usbState == .communicating else {
            interface6HandshakeMessage =
                "Run Check USB Connection first to initialise interface 6."
            return
        }

        interface6HandshakeInProgress = true
        interface6HandshakeMessage =
            "Sending one vendor control request through interface 6..."

        let service = usbService

        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            let result: Result<(
                status: Int32,
                transferred: UInt32,
                response: UInt8,
                elapsedMilliseconds: Double,
                closeStatus: Int32,
                releaseStatus: Int32
            ), Error>

            do {
                result = .success(
                    try service.performInterface6FirmwareHandshakeProbe()
                )
            } catch {
                result = .failure(error)
            }

            DispatchQueue.main.async { [weak self] in
                guard let self else { return }
                self.interface6HandshakeInProgress = false

                switch result {
                case .success(let result):
                    let status = String(
                        format: "0x%08X",
                        UInt32(bitPattern: result.status)
                    )
                    let byte = String(format: "0x%02X", result.response)

                    let interpretation: String
                    if result.status != kIOReturnSuccess {
                        interpretation =
                            "The transfer failed. No retry was attempted."
                    } else if result.transferred != 1 {
                        interpretation =
                            "The reply was not one byte. No retry was attempted."
                    } else if result.response == 0x01 {
                        interpretation =
                            "The original driver treats 0x01 as a retry condition, not proof of readiness."
                    } else {
                        interpretation =
                            "A one-byte reply was received. Its meaning is not yet established."
                    }

                    self.usbState = .unknown
                    self.usbCheckMessage =
                        "Interface 6 was closed after the one-shot readiness request. Re-run Check USB Connection before another USB diagnostic."

                    let closeStatus = String(
                        format: "0x%08X",
                        UInt32(bitPattern: result.closeStatus)
                    )
                    let releaseStatus = String(
                        format: "0x%08X",
                        UInt32(bitPattern: result.releaseStatus)
                    )
                    let cleanup = result.closeStatus == kIOReturnSuccess &&
                                  result.releaseStatus == kIOReturnSuccess
                        ? "Interface 6 closed and released normally."
                        : "Cleanup result: close=\(closeStatus), release=\(releaseStatus)."

                    self.interface6HandshakeMessage =
                        "IOReturn: \(result.status) (\(status)); " +
                        "bytes: \(result.transferred); reply: \(byte); " +
                        "time: \(String(format: "%.1f", result.elapsedMilliseconds)) ms. " +
                        interpretation + " " + cleanup

                case .failure(let error):
                    self.interface6HandshakeMessage =
                        "Probe could not run: \(error.localizedDescription)"
                }
            }
        }
    }

    func testInterface6LinuxBootStatus() {
        guard !linuxBootStatusInProgress else { return }
        guard usbState == .interfaceInitialised ||
              usbState == .communicating else {
            linuxBootStatusMessage =
                "Run Check USB Connection first to initialise interface 6."
            return
        }

        linuxBootStatusInProgress = true
        linuxBootStatusMessage =
            "Reading one 18-byte Linux boot-status response through interface 6..."

        let service = usbService

        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            let result: Result<(
                status: Int32,
                transferred: UInt32,
                response: [UInt8],
                elapsedMilliseconds: Double
            ), Error>

            do {
                result = .success(
                    try service.performInterface6LinuxBootStatusProbe()
                )
            } catch {
                result = .failure(error)
            }

            DispatchQueue.main.async { [weak self] in
                guard let self else { return }
                self.linuxBootStatusInProgress = false

                switch result {
                case .success(let result):
                    let status = String(
                        format: "0x%08X",
                        UInt32(bitPattern: result.status)
                    )
                    let bytes = result.response
                        .map { String(format: "%02X", $0) }
                        .joined(separator: " ")
                    let firstByte = result.response.first ?? 0

                    let interpretation: String
                    if result.status != kIOReturnSuccess {
                        interpretation =
                            "Transfer failed. No retry or reset was attempted."
                    } else if result.transferred != 18 {
                        interpretation =
                            "Reply length differs from Linux's requested 18 bytes."
                    } else if firstByte == 0x01 {
                        interpretation =
                            "Linux defines 0x01 as BOOT_LOADING."
                    } else if firstByte == 0x02 {
                        interpretation =
                            "Linux defines 0x02 as BOOT_READY. This confirms boot readiness only, not CoreAudio stream publication."
                    } else {
                        interpretation =
                            "First byte is not one of Linux's documented loading/ready values."
                    }

                    self.linuxBootStatusMessage =
                        "IOReturn: \(result.status) (\(status)); " +
                        "bytes: \(result.transferred); reply: [\(bytes)]; " +
                        "time: \(String(format: "%.1f", result.elapsedMilliseconds)) ms. " +
                        interpretation

                case .failure(let error):
                    self.linuxBootStatusMessage =
                        "Probe could not run: \(error.localizedDescription)"
                }
            }
        }
    }

    func testIOUSBHostDeviceAccess() {
        guard !hostDeviceAccessInProgress else { return }
        guard usbState == .interfaceInitialised ||
              usbState == .communicating else {
            hostDeviceAccessMessage =
                "Run Check USB Connection first to identify the Mbox 2."
            return
        }

        hostDeviceAccessInProgress = true
        hostDeviceAccessMessage =
            "Opening and immediately closing an ordinary IOUSBHostDevice session..."

        let service = usbService

        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            let result: Result<Void, Error>
            do {
                try service.probeIOUSBHostDeviceAccess()
                result = .success(())
            } catch {
                result = .failure(error)
            }

            DispatchQueue.main.async { [weak self] in
                guard let self else { return }
                self.hostDeviceAccessInProgress = false

                switch result {
                case .success:
                    self.hostDeviceAccessMessage =
                        "SUCCESS: options=none opened the IOUSBHostDevice session and destroy() closed it. No USB request, configuration change, device capture, or audio-interface open was performed."

                case .failure(let error):
                    self.hostDeviceAccessMessage =
                        "Could not open an ordinary IOUSBHostDevice session: \(error.localizedDescription)"
                }
            }
        }
    }

    // Manual test only: ordinary device open followed immediately by close.
    func testDeviceInterfaceOpen() {
        deviceInterfaceMessage = "Testing ordinary USB device open..."
        do {
            try usbService.openDeviceInterface182()
            defer { usbService.closeDeviceInterface182() }
            deviceInterfaceMessage =
                "USBDeviceOpen succeeded. USBDeviceClose was issued."
        } catch {
            deviceInterfaceMessage = error.localizedDescription
        }
    }

    func inspectInterface6Pipes() {
        guard usbState == .interfaceInitialised ||
              usbState == .communicating else {

            interface6Pipes = []
            pipeInspectionMessage = "Initialise interface 6 before inspecting its pipes."
            return
        }

        interface6Pipes = []
        pipeInspectionMessage = "Reading interface 6 pipe properties..."

        do {
            let pipes = try usbService.inspectInterface6Pipes()

            interface6Pipes = pipes
            pipeInspectionMessage =
                "Successfully read properties for \(pipes.count) pipe(s)."

        } catch {
            pipeInspectionMessage = error.localizedDescription
        }
    }

    func readInterface6BulkInOnce() {
        guard usbState == .interfaceInitialised ||
              usbState == .communicating else {
            bulkReadMessage = "Interface 6 must be initialised before reading."
            return
        }

        guard let pipe = interface6Pipes.first(where: {
            $0.endpointAddress == 0x82 &&
            $0.direction == 1 &&
            ($0.transferType & 0x03) == 2
        }) else {
            bulkReadMessage = "Verified bulk IN endpoint 0x82 was not found. Inspect USB pipes first."
            return
        }

        bulkReadMessage = "Performing one read from endpoint 0x82..."

        do {
            let data = try usbService.readBulkData(
                from: pipe,
                maximumBytes: 16,
                timeoutMilliseconds: 250
            )
            let hexBytes = data.map {
                String(format: "%02X", Int($0))
            }.joined(separator: " ")

            if data.isEmpty {
                bulkReadMessage = "Read succeeded: 0 bytes received."
            } else {
                bulkReadMessage = "Read succeeded: \(data.count) byte(s). Data: \(hexBytes)"
            }
        } catch {
            bulkReadMessage = "Read failed: \(error.localizedDescription)"
        }
    }

    func initialiseAudioInterfaces() {
        guard usbState == .interfaceInitialised ||
              usbState == .communicating else {

            audioInterfaceResults = []
            audioInterfaceMessage = "Initialise interface 6 before opening audio interfaces."
            return
        }

        audioInterfaceResults = []
        audioInterfaceMessage = "Opening audio interfaces 2, 4 and 5..."

        do {
            let results = try usbService.initialiseAudioInterfaces()

            audioInterfaceResults = results

            let openedCount = results.filter { $0.isOpen }.count

            audioInterfaceMessage =
                "Opened \(openedCount) of \(results.count) audio interfaces."

        } catch {
            audioInterfaceMessage = error.localizedDescription
        }
    }
}
