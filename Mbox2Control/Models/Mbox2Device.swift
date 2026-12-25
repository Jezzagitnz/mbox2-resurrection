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


    // Read-only Core Audio check: reports whether the physical device has
    // published stream objects. It does not start devices or touch USB.
    var coreAudioInventoryMessage = "Core Audio stream inventory has not been run."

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
                return status == noErr ? (value as String) : "<unavailable: OSStatus \\(status)>"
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
                return status == noErr ? String(value) : "<unavailable: OSStatus \\(status)>"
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
                return status == noErr ? String(format: "%.0f Hz", value) : "<unavailable: OSStatus \\(status)>"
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
                    report.append("    stream object \(streamID): \(directionText)")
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
