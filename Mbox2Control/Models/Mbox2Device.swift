import Foundation
import Observation
import CoreAudio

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
    var coreAudioInventoryMessage = "Core Audio stream inventory has not been run."
    var audioInterfaceMessage = "Audio interface inspection has not been run."

    var driverState: Mbox2DriverState = .notInstalled
    var spdifState: Mbox2SPDIFState = .unknown
    var firmwareState: Mbox2FirmwareState = .notQueried
    var firmwareVersion: String?

    var selectedSampleRate: Mbox2SampleRate = .rate44100
    var selectedBitDepth: Mbox2BitDepth = .bit24
    var selectedClockSource: Mbox2ClockSource = .internalClock

    init() {}

    // Registry-only presence check. It does not open an interface or send
    // any USB request, so the no-match ownership experiment can be selected
    // even when interface 6 is unavailable.
    func checkDevicePresence() {
        connectionState = .unavailable
        usbCheckMessage = "Checking the IOUSBHost registry for the Mbox 2..."

        do {
            try usbService.checkDevicePresence()
            connectionState = .detected
            usbCheckMessage =
                "Mbox 2 found in the IOUSBHost registry. This is a read-only presence result; no interface was opened and no USB request was sent."
        } catch {
            connectionState = .notDetected
            usbCheckMessage =
                "Mbox 2 was not found as a registered IOUSBHostDevice service: \(error.localizedDescription)"
        }
    }

    func checkUSBConnection() {
        guard !cooperativeInterfaceOpenInProgress else {
            usbCheckMessage = "Wait for the cooperative ordinary-open diagnostic to finish."
            return
        }
        usbState = .unknown

        interface6Pipes = []
        pipeInspectionMessage = "Run pipe inspection after initialising interface 6."

        audioInterfaceResults = []
        audioInterfaceMessage = "Audio interface inspection has not been run."

        usbCheckMessage = "Opening interface 6 through ordinary non-seizing access..."

        do {
            let interfaceInfo = try usbService.initialiseInterface6()

            connectionState = .detected
            usbState = .interfaceInitialised
            usbCheckMessage =
                "Mbox 2 interface 6 was successfully initialised via " +
                interfaceInfo.discoveryPath + "."

        } catch {
            usbState = .notCommunicating
            let openError = error.localizedDescription
            do {
                try usbService.checkDevicePresence()
                connectionState = .detected
                usbCheckMessage =
                    "The Mbox 2 is present, but interface 6 could not be opened: \(openError). The parent device remains available for the separate no-match ownership investigation."
            } catch {
                connectionState = .unavailable
                usbCheckMessage =
                    "Interface 6 could not be opened (\(openError)); the Mbox 2 parent service could not be confirmed either (\(error.localizedDescription))."
            }
        }
    }

    var interface6HandshakeMessage = "Interface-6 handshake test has not been run."
    var interface6HandshakeInProgress = false
    var linuxBootStatusMessage = "Linux boot-status probe has not been run."
    var linuxBootStatusInProgress = false
    var hostDeviceAccessMessage = "IOUSBHostDevice access check has not been run."
    var hostDeviceAccessInProgress = false

    var noMatchHandoffMessage = "No-match configuration handoff has not been run."
    var noMatchHandoffSucceeded = false
    var audioInterfaceOpenProbeResults: [Mbox2AudioInterfaceProbeResult] = []
    var audioInterfaceOpenProbeMessage = "Post-handoff ordinary audio-interface open test has not been run."
    var audioInterfaceOpenProbeInProgress = false
    var cooperativeInterfaceOpenResults: [Mbox2CooperativeInterfaceOpenResult] = []
    var cooperativeInterfaceOpenMessage = "Cooperative ordinary-open test has not been run."
    var cooperativeInterfaceOpenInProgress = false
    var noMatchHandoffInProgress = false
    var normalMatchingRestoreMessage = "Normal interface matching has not been restored by this app."
    var normalMatchingRestoreInProgress = false
    var directInterfaceSnapshotMessage = "Direct interface-child registry snapshot has not been refreshed."
    var directInterfaceSnapshotInProgress = false

    // Manual test only: follows the original driver's bounded retry loop.
    func testInterface6FirmwareHandshake() {
        guard !interface6HandshakeInProgress,
              !cooperativeInterfaceOpenInProgress else { return }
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
                elapsedMilliseconds: Double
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

                    self.interface6HandshakeMessage =
                        "IOReturn: \(result.status) (\(status)); " +
                        "bytes: \(result.transferred); reply: \(byte); " +
                        "time: \(String(format: "%.1f", result.elapsedMilliseconds)) ms. " +
                        interpretation

                case .failure(let error):
                    self.interface6HandshakeMessage =
                        "Probe could not run: \(error.localizedDescription)"
                }
            }
        }
    }

    func testInterface6LinuxBootStatus() {
        guard !linuxBootStatusInProgress,
              !cooperativeInterfaceOpenInProgress else { return }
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
        guard !hostDeviceAccessInProgress,
              !cooperativeInterfaceOpenInProgress,
              !noMatchHandoffInProgress,
              !normalMatchingRestoreInProgress,
              !audioInterfaceOpenProbeInProgress else { return }
        guard connectionState == .detected else {
            hostDeviceAccessMessage =
                "Run the read-only Check Device Presence step first."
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



    // Read-only follow-up for the no-match test. This only refreshes the
    // IORegistry child snapshot; it does not resend SET_CONFIGURATION.
    func refreshDirectInterfaceSnapshot() {
        guard !directInterfaceSnapshotInProgress else { return }
        guard connectionState == .detected else {
            directInterfaceSnapshotMessage =
                "Check device presence before refreshing the interface-child registry."
            return
        }

        directInterfaceSnapshotInProgress = true
        directInterfaceSnapshotMessage = "Refreshing direct interface-child registry snapshot..."

        let service = usbService

        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            let result: Result<Mbox2InterfaceRegistrySnapshot, Error>
            do {
                result = .success(try service.inspectDirectInterfaceChildren())
            } catch {
                result = .failure(error)
            }

            DispatchQueue.main.async { [weak self] in
                guard let self else { return }
                self.directInterfaceSnapshotInProgress = false

                switch result {
                case .success(let snapshot):
                    let interfaces = snapshot.interfaceNumbers
                        .map { String($0) }
                        .joined(separator: ", ")
                    self.directInterfaceSnapshotMessage =
                        "Read-only snapshot: \(interfaces.isEmpty ? "no direct IOUSBHostInterface children visible" : "interfaces " + interfaces) " +
                        "(\(snapshot.directInterfaceChildCount) direct interface children). " +
                        "No USB request, configuration change, or interface open was performed."
                case .failure(let error):
                    self.directInterfaceSnapshotMessage =
                        "Registry snapshot failed: \(error.localizedDescription)"
                }
            }
        }
    }

    // State-changing ownership experiment. The UI must obtain explicit
    // confirmation before calling this method.
    func testNoMatchConfigurationHandoff() {
        guard !noMatchHandoffInProgress,
              !normalMatchingRestoreInProgress,
              !audioInterfaceOpenProbeInProgress,
              !cooperativeInterfaceOpenInProgress else { return }

        noMatchHandoffInProgress = true
        noMatchHandoffSucceeded = false
        audioInterfaceOpenProbeResults = []
        audioInterfaceOpenProbeMessage = "Run the ordinary open/close probe after a successful no-match handoff."
        noMatchHandoffMessage =
            "Closing this app's existing USB handles and requesting configuration 1 with interface matching disabled..."

        let service = usbService

        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            let result: Result<Mbox2ConfigurationTransitionResult, Error>
            do {
                result = .success(try service.performNoMatchConfigurationHandoff())
            } catch {
                result = .failure(error)
            }

            DispatchQueue.main.async { [weak self] in
                guard let self else { return }
                self.noMatchHandoffInProgress = false
                self.usbState = .unknown
                self.interface6Pipes = []
                self.pipeInspectionMessage =
                    "Interface 6 was closed before the configuration handoff."
                self.audioInterfaceResults = []
                self.audioInterfaceMessage =
                    "No audio interfaces were opened by the handoff test."

                switch result {
                case .success(let value):
                    self.noMatchHandoffSucceeded = true
                    self.connectionState = .detected
                    self.usbCheckMessage =
                        "Configuration 1 was selected without interface matching. Re-open interface 6 only after reviewing the result."
                    self.noMatchHandoffMessage =
                        "SUCCESS — SET_CONFIGURATION(1), matchInterfaces=false. " +
                        "Before: \(value.beforeInterfaceNumbers.map { String($0) }.joined(separator: ", ").ifEmpty("none")) " +
                        "(\(value.beforeChildCount) direct interface children). " +
                        "After: \(value.afterInterfaceNumbers.map { String($0) }.joined(separator: ", ").ifEmpty("none")) " +
                        "(\(value.afterChildCount) direct interface children). " +
                        "Elapsed: \(String(format: "%.1f", value.elapsedMilliseconds)) ms. " +
                        "No replacement interface was opened. The snapshot is immediate; child services may not yet be published."
                case .failure(let error):
                    self.noMatchHandoffSucceeded = false
                    self.noMatchHandoffMessage =
                        "Configuration handoff failed: \(error.localizedDescription). " +
                        "This app's interface handles have been closed; no seize/capture fallback or automatic restoration was attempted."
                }
            }
        }
    }

    // Ordinary, non-seizing ownership experiment. The initial open attempt
    // may notify an existing owner; retry once only if that owner closes.
    func testCooperativeAudioInterfaceOpen() {
        guard !cooperativeInterfaceOpenInProgress,
              !audioInterfaceOpenProbeInProgress,
              !noMatchHandoffInProgress,
              !normalMatchingRestoreInProgress,
              !interface6HandshakeInProgress,
              !linuxBootStatusInProgress,
              !hostDeviceAccessInProgress else {
            cooperativeInterfaceOpenMessage =
                "Another USB diagnostic is active. Wait for it to finish before running this test."
            return
        }

        guard !noMatchHandoffSucceeded else {
            cooperativeInterfaceOpenMessage =
                "Restore normal interface matching before testing cooperative ownership."
            return
        }

        cooperativeInterfaceOpenInProgress = true
        cooperativeInterfaceOpenResults = []
        cooperativeInterfaceOpenMessage =
            "Making one ordinary open attempt on interfaces 2, 4 and 5. Waiting briefly for a service WasClosed notification before at most one retry; if access succeeds, observing for a competing open attempt for up to 500 ms..."

        let service = usbService

        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            let result: Result<[Mbox2CooperativeInterfaceOpenResult], Error>
            do {
                result = .success(try service.probeCooperativeAudioInterfaceOpen())
            } catch {
                result = .failure(error)
            }

            DispatchQueue.main.async { [weak self] in
                guard let self else { return }
                self.cooperativeInterfaceOpenInProgress = false

                switch result {
                case .success(let values):
                    self.cooperativeInterfaceOpenResults = values
                    self.cooperativeInterfaceOpenMessage = values.map { value in
                        "Interface \(value.interfaceNumber): " +
                        (value.initialOpenSucceeded ? "OPENED IMMEDIATELY" :
                            (value.retryOpenSucceeded ? "COOPERATIVE RELEASE + RETRY SUCCEEDED" :
                                "NO ACCESS")) +
                        " — \(value.message)"
                    }.joined(separator: "  ")
                case .failure(let error):
                    self.cooperativeInterfaceOpenMessage =
                        "Cooperative ordinary-open diagnostic failed: \(error.localizedDescription)"
                }
            }
        }
    }

    // Manual ownership test after a successful no-match handoff. Each
    // interface is opened through ordinary USBInterfaceOpen and immediately
    // closed; no audio transfer or alternate-setting change is performed.
    func testPostHandoffAudioInterfaceOpenClose() {
        guard noMatchHandoffSucceeded,
              !audioInterfaceOpenProbeInProgress,
              !cooperativeInterfaceOpenInProgress,
              !noMatchHandoffInProgress,
              !normalMatchingRestoreInProgress else {
            audioInterfaceOpenProbeMessage =
                "Run a successful no-match configuration handoff first."
            return
        }

        audioInterfaceOpenProbeInProgress = true
        audioInterfaceOpenProbeResults = []
        audioInterfaceOpenProbeMessage =
            "Testing ordinary open/close access to interfaces 2, 4 and 5 one at a time..."

        let service = usbService

        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            let result: Result<[Mbox2AudioInterfaceProbeResult], Error>
            do {
                result = .success(try service.probeAudioInterfaceOpenClose())
            } catch {
                result = .failure(error)
            }

            DispatchQueue.main.async { [weak self] in
                guard let self else { return }
                self.audioInterfaceOpenProbeInProgress = false

                switch result {
                case .success(let values):
                    self.audioInterfaceOpenProbeResults = values
                    let summary = values.map { value in
                        "Interface \(value.interfaceNumber): " +
                        (value.succeeded ? "HOST + LEGACY ACCESS OK" : "ACCESS INCOMPLETE") +
                        " — \(value.message)"
                    }.joined(separator: "  ")
                    self.audioInterfaceOpenProbeMessage = summary
                case .failure(let error):
                    self.audioInterfaceOpenProbeMessage =
                        "Ordinary audio-interface enumeration failed: \(error.localizedDescription)"
                }
            }
        }
    }

    // Separate, state-changing operation. The UI must obtain explicit
    // confirmation; this is never called automatically after the no-match test.
    func restoreNormalInterfaceMatching() {
        guard !normalMatchingRestoreInProgress,
              !noMatchHandoffInProgress,
              !audioInterfaceOpenProbeInProgress,
              !cooperativeInterfaceOpenInProgress else { return }

        normalMatchingRestoreInProgress = true
        normalMatchingRestoreMessage =
            "Requesting configuration 1 with normal macOS interface matching..."

        let service = usbService

        DispatchQueue.global(qos: .userInitiated).async { [weak self] in
            let result: Result<Mbox2ConfigurationTransitionResult, Error>
            do {
                result = .success(try service.restoreNormalInterfaceMatching())
            } catch {
                result = .failure(error)
            }

            DispatchQueue.main.async { [weak self] in
                guard let self else { return }
                self.normalMatchingRestoreInProgress = false
                self.usbState = .unknown
                self.interface6Pipes = []
                self.audioInterfaceResults = []

                switch result {
                case .success(let value):
                    self.noMatchHandoffSucceeded = false
                    self.connectionState = .detected
                    self.usbCheckMessage =
                        "Normal interface matching was requested. Apple audio stream publication still needs independent verification."
                    self.normalMatchingRestoreMessage =
                        "SUCCESS — SET_CONFIGURATION(1), matchInterfaces=true. " +
                        "Before: \(value.beforeInterfaceNumbers.map { String($0) }.joined(separator: ", ").ifEmpty("none")); " +
                        "after snapshot: \(value.afterInterfaceNumbers.map { String($0) }.joined(separator: ", ").ifEmpty("none")). " +
                        "Elapsed: \(String(format: "%.1f", value.elapsedMilliseconds)) ms. " +
                        "This requests normal matching; it does not prove CoreAudio streams are available."
                case .failure(let error):
                    self.normalMatchingRestoreMessage =
                        "Normal matching request failed: \(error.localizedDescription). No seize/capture fallback was attempted."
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


    func inspectCoreAudioStreamPublication() {
        coreAudioInventoryMessage = "Querying Core Audio device and stream properties (read-only)..."

        var deviceAddress = AudioObjectPropertyAddress(
            mSelector: kAudioHardwarePropertyDevices,
            mScope: kAudioObjectPropertyScopeGlobal,
            mElement: kAudioObjectPropertyElementMain
        )
        var deviceBytes: UInt32 = 0
        let sizeStatus = AudioObjectGetPropertyDataSize(
            AudioObjectID(kAudioObjectSystemObject), &deviceAddress, 0, nil, &deviceBytes
        )
        guard sizeStatus == noErr else {
            coreAudioInventoryMessage = "Could not size the Core Audio device list: OSStatus \(sizeStatus)."
            return
        }
        guard deviceBytes % UInt32(MemoryLayout<AudioDeviceID>.stride) == 0 else {
            coreAudioInventoryMessage = "Core Audio returned an invalid device-list byte count: \(deviceBytes)."
            return
        }

        let deviceCount = Int(deviceBytes) / MemoryLayout<AudioDeviceID>.stride
        var deviceIDs = [AudioDeviceID](repeating: 0, count: deviceCount)
        if deviceCount > 0 {
            let readStatus = deviceIDs.withUnsafeMutableBufferPointer { buffer -> OSStatus in
                var actualBytes = deviceBytes
                return AudioObjectGetPropertyData(
                    AudioObjectID(kAudioObjectSystemObject), &deviceAddress, 0, nil,
                    &actualBytes, buffer.baseAddress!
                )
            }
            guard readStatus == noErr else {
                coreAudioInventoryMessage = "Could not read the Core Audio device list: OSStatus \(readStatus)."
                return
            }
        }

        var report: [String] = [
            "READ-ONLY CORE AUDIO STREAM PUBLICATION CHECK",
            "No IOProc/device start, settings change, USB open or USB request is performed."
        ]
        var matched = 0

        func channelConfiguration(
            deviceID: AudioDeviceID,
            scope: AudioObjectPropertyScope
        ) -> String {
            var address = AudioObjectPropertyAddress(
                mSelector: kAudioDevicePropertyStreamConfiguration,
                mScope: scope,
                mElement: kAudioObjectPropertyElementMain
            )
            var byteCount: UInt32 = 0
            let sizeStatus = AudioObjectGetPropertyDataSize(
                deviceID, &address, 0, nil, &byteCount
            )
            guard sizeStatus == noErr else {
                return "query error OSStatus \(sizeStatus)"
            }

            guard let bufferOffset = MemoryLayout<AudioBufferList>.offset(of: \.mBuffers),
                  Int(byteCount) >= bufferOffset else {
                return "invalid buffer-list size \(byteCount)"
            }

            let storage = UnsafeMutableRawPointer.allocate(
                byteCount: Int(byteCount),
                alignment: MemoryLayout<AudioBufferList>.alignment
            )
            defer { storage.deallocate() }

            let readStatus = AudioObjectGetPropertyData(
                deviceID, &address, 0, nil, &byteCount, storage
            )
            guard readStatus == noErr else {
                return "read error OSStatus \(readStatus)"
            }

            let list = storage.assumingMemoryBound(to: AudioBufferList.self)
            let bufferCount = Int(list.pointee.mNumberBuffers)
            let bufferSize = MemoryLayout<AudioBuffer>.stride
            guard bufferCount <= (Int(byteCount) - bufferOffset) / bufferSize else {
                return "invalid buffer count \(bufferCount) for \(byteCount) bytes"
            }

            var totalChannels: UInt32 = 0
            for index in 0..<bufferCount {
                let bufferPointer = storage
                    .advanced(by: bufferOffset + index * bufferSize)
                    .assumingMemoryBound(to: AudioBuffer.self)
                totalChannels += bufferPointer.pointee.mNumberChannels
            }
            return "\(bufferCount) buffer(s), \(totalChannels) channel(s)"
        }


        for audioDeviceID in deviceIDs {
            var nameAddress = AudioObjectPropertyAddress(
                mSelector: kAudioObjectPropertyName,
                mScope: kAudioObjectPropertyScopeGlobal,
                mElement: kAudioObjectPropertyElementMain
            )
            var deviceName: CFString = "" as CFString
            var nameBytes = UInt32(MemoryLayout<CFString>.size)
            let nameStatus = AudioObjectGetPropertyData(
                audioDeviceID, &nameAddress, 0, nil, &nameBytes, &deviceName
            )
            let name = nameStatus == noErr ? (deviceName as String) : "<name unavailable>"
            let foldedName = name.lowercased()
            guard foldedName.contains("mbox") ||
                  foldedName.contains("digidesign") ||
                  foldedName.contains("avid") else { continue }

            matched += 1
            let kind = foldedName.contains("diy")
                ? "MboxDIY virtual control"
                : foldedName.contains("digidesign")
                    ? "Physical Digidesign device"
                    : "Other Mbox-like device"
            report.append("")
            report.append("\(kind): \(name) [AudioDeviceID \(audioDeviceID)]")

            func readStringProperty(_ selector: AudioObjectPropertySelector) -> String {
                var address = AudioObjectPropertyAddress(
                    mSelector: selector,
                    mScope: kAudioObjectPropertyScopeGlobal,
                    mElement: kAudioObjectPropertyElementMain
                )
                var value: CFString = "" as CFString
                var bytes = UInt32(MemoryLayout<CFString>.size)
                let status = AudioObjectGetPropertyData(
                    audioDeviceID, &address, 0, nil, &bytes, &value
                )
                return status == noErr ? (value as String) : "<unavailable: OSStatus \(status)>"
            }

            func readUInt32Property(_ selector: AudioObjectPropertySelector) -> String {
                var address = AudioObjectPropertyAddress(
                    mSelector: selector,
                    mScope: kAudioObjectPropertyScopeGlobal,
                    mElement: kAudioObjectPropertyElementMain
                )
                var value: UInt32 = 0
                var bytes = UInt32(MemoryLayout<UInt32>.size)
                let status = AudioObjectGetPropertyData(
                    audioDeviceID, &address, 0, nil, &bytes, &value
                )
                return status == noErr ? String(value) : "<unavailable: OSStatus \(status)>"
            }

            func readFloat64Property(_ selector: AudioObjectPropertySelector) -> String {
                var address = AudioObjectPropertyAddress(
                    mSelector: selector,
                    mScope: kAudioObjectPropertyScopeGlobal,
                    mElement: kAudioObjectPropertyElementMain
                )
                var value: Float64 = 0
                var bytes = UInt32(MemoryLayout<Float64>.size)
                let status = AudioObjectGetPropertyData(
                    audioDeviceID, &address, 0, nil, &bytes, &value
                )
                return status == noErr ? String(format: "%.0f Hz", value) : "<unavailable: OSStatus \(status)>"
            }

            report.append("  UID: " + readStringProperty(kAudioDevicePropertyDeviceUID))
            report.append("  model UID: " + readStringProperty(kAudioDevicePropertyModelUID))
            report.append("  transport type: " + readUInt32Property(kAudioDevicePropertyTransportType))
            report.append("  nominal sample rate: " + readFloat64Property(kAudioDevicePropertyNominalSampleRate))
            report.append("  alive: " + readUInt32Property(kAudioDevicePropertyDeviceIsAlive))
            report.append("  running: " + readUInt32Property(kAudioDevicePropertyDeviceIsRunning))

            for (scopeName, scope) in [
                ("global", kAudioObjectPropertyScopeGlobal),
                ("input", kAudioObjectPropertyScopeInput),
                ("output", kAudioObjectPropertyScopeOutput)
            ] {
                var streamsAddress = AudioObjectPropertyAddress(
                    mSelector: kAudioDevicePropertyStreams,
                    mScope: scope,
                    mElement: kAudioObjectPropertyElementMain
                )
                var streamBytes: UInt32 = 0
                let streamSizeStatus = AudioObjectGetPropertyDataSize(
                    audioDeviceID, &streamsAddress, 0, nil, &streamBytes
                )
                guard streamSizeStatus == noErr else {
                    report.append("  \(scopeName) streams: query error OSStatus \(streamSizeStatus)")
                    continue
                }
                guard streamBytes % UInt32(MemoryLayout<AudioStreamID>.stride) == 0 else {
                    report.append("  \(scopeName) streams: invalid byte count \(streamBytes)")
                    continue
                }

                let streamCount = Int(streamBytes) / MemoryLayout<AudioStreamID>.stride
                var streamIDs = [AudioStreamID](repeating: 0, count: streamCount)
                if streamCount > 0 {
                    let streamReadStatus = streamIDs.withUnsafeMutableBufferPointer { buffer -> OSStatus in
                        var actualBytes = streamBytes
                        return AudioObjectGetPropertyData(
                            audioDeviceID, &streamsAddress, 0, nil,
                            &actualBytes, buffer.baseAddress!
                        )
                    }
                    guard streamReadStatus == noErr else {
                        report.append("  \(scopeName) streams: read error OSStatus \(streamReadStatus)")
                        continue
                    }
                }

                report.append("  \(scopeName) streams: \(streamCount)")
                if scopeName != "global" {
                    report.append("  \(scopeName) channel configuration: " +
                                  channelConfiguration(deviceID: audioDeviceID, scope: scope))
                }
                for streamID in streamIDs {
                    var directionAddress = AudioObjectPropertyAddress(
                        mSelector: kAudioStreamPropertyDirection,
                        mScope: kAudioObjectPropertyScopeGlobal,
                        mElement: kAudioObjectPropertyElementMain
                    )
                    var direction: UInt32 = 99
                    var directionBytes = UInt32(MemoryLayout<UInt32>.size)
                    let directionStatus = AudioObjectGetPropertyData(
                        streamID, &directionAddress, 0, nil,
                        &directionBytes, &direction
                    )
                    let directionText: String
                    if directionStatus != noErr {
                        directionText = "direction unavailable (OSStatus \(directionStatus))"
                    } else if direction == 1 {
                        directionText = "input"
                    } else if direction == 0 {
                        directionText = "output"
                    } else {
                        directionText = "unknown direction \(direction)"
                    }
                    var activeAddress = AudioObjectPropertyAddress(
                        mSelector: kAudioStreamPropertyIsActive,
                        mScope: kAudioObjectPropertyScopeGlobal,
                        mElement: kAudioObjectPropertyElementMain
                    )
                    var isActive: UInt32 = 0
                    var activeBytes = UInt32(MemoryLayout<UInt32>.size)
                    let activeStatus = AudioObjectGetPropertyData(
                        streamID, &activeAddress, 0, nil, &activeBytes, &isActive
                    )
                    let activeText = activeStatus == noErr
                        ? (isActive == 0 ? "inactive" : "active")
                        : "active state unavailable (OSStatus \\(activeStatus))"

                    func streamFormat(_ selector: AudioObjectPropertySelector) -> String {
                        var address = AudioObjectPropertyAddress(
                            mSelector: selector,
                            mScope: kAudioObjectPropertyScopeGlobal,
                            mElement: kAudioObjectPropertyElementMain
                        )
                        var format = AudioStreamBasicDescription()
                        var bytes = UInt32(MemoryLayout<AudioStreamBasicDescription>.size)
                        let status = AudioObjectGetPropertyData(
                            streamID, &address, 0, nil, &bytes, &format
                        )
                        guard status == noErr else {
                            return "unavailable (OSStatus \\(status))"
                        }
                        return String(
                            format: "%.0f Hz, format 0x%08X, %u-bit, %u ch, %u bytes/frame",
                            format.mSampleRate,
                            format.mFormatID,
                            format.mBitsPerChannel,
                            format.mChannelsPerFrame,
                            format.mBytesPerFrame
                        )
                    }

                    report.append("    stream object \\(streamID): \\(directionText), \\(activeText)")
                    report.append("      virtual format: " + streamFormat(kAudioStreamPropertyVirtualFormat))
                    report.append("      physical format: " + streamFormat(kAudioStreamPropertyPhysicalFormat))
                }
            }
        }

        if matched == 0 {
            report.append("")
            report.append("No Mbox-, Digidesign- or Avid-named Core Audio devices were found.")
        }
        coreAudioInventoryMessage = report.joined(separator: "\n")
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

private extension String {
    func ifEmpty(_ fallback: String) -> String {
        isEmpty ? fallback : self
    }
}

