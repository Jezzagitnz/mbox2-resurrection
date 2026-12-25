import SwiftUI
import AppKit

struct ContentView: View {

    @State private var device = Mbox2Device()
    @State private var showDebugSection = false
    @State private var showInterface6HandshakeConfirmation = false
    @State private var isLinuxBootStatusProbeSelected = false
    @State private var isHostDeviceAccessProbeSelected = false

    // MARK: - Hardware Image

    private var mboxImage: NSImage? {
        let url =
            Bundle.main.url(forResource: "Mbox2", withExtension: "png")
            ?? Bundle.main.url(
                forResource: "Mbox2",
                withExtension: "png",
                subdirectory: "Resources"
            )

        guard let url else { return nil }
        return NSImage(contentsOf: url)
    }

    // MARK: - Main Window

    var body: some View {
        VStack(spacing: 0) {
            ScrollView {
                VStack(alignment: .leading, spacing: 20) {
                    hardwarePanel

                    HStack(alignment: .top, spacing: 16) {
                        audioPanel
                        clockPanel
                    }

                    debugSection
                }
                .padding(24)
            }

            Divider()
            footer
        }
        .frame(minWidth: 720, minHeight: 580)
        .background(Color(nsColor: .windowBackgroundColor))
        .alert(
            "Confirm one Mbox 2 USB request",
            isPresented: $showInterface6HandshakeConfirmation
        ) {
            Button("Continue", role: .destructive) {
                if isHostDeviceAccessProbeSelected {
                    device.testIOUSBHostDeviceAccess()
                } else if isLinuxBootStatusProbeSelected {
                    device.testInterface6LinuxBootStatus()
                } else {
                    device.testInterface6FirmwareHandshake()
                }
            }
            Button("Cancel", role: .cancel) {}
        } message: {
            if isHostDeviceAccessProbeSelected {
                Text(
                    "PLUG IN THE MBOX 2 BEFORE CONTINUING. This opens a normal IOUSBHostDevice user-space session with options=none and immediately closes it. It sends no USB request and does not reset, reconfigure, capture, seize, or open an audio interface."
                )
            } else if isLinuxBootStatusProbeSelected {
                Text(
                    "PLUG IN THE MBOX 2 BEFORE CONTINUING. This sends one vendor-specific IN request (0xC0/0x85), wValue=1, wIndex=0, asking for 18 status bytes. It is a read-only status query: no reset, reconfiguration, polling, or audio-interface open is performed."
                )
            } else {
                Text(
                    "PLUG IN THE MBOX 2 BEFORE CONTINUING. Interface 6 must already be open. This sends exactly one vendor-specific device-recipient IN request on endpoint zero: 0xC0/0x85, wValue=1, wIndex=1, wLength=1. It may change the device's internal readiness state. No retry, reset, reconfiguration, parent-device open, or streaming-interface open follows. Stop if the device/session disappears."
                )
            }
        }
    }

    // MARK: - Hardware

    private var hardwarePanel: some View {
        VStack(alignment: .leading, spacing: 16) {
            sectionHeading(
                "Hardware",
                subtitle: "Connected audio interface"
            )

            HStack(spacing: 18) {
                Group {
                    if let image = mboxImage {
                        Image(nsImage: image)
                            .resizable()
                            .scaledToFit()
                    } else {
                        Image(systemName: "waveform")
                            .font(.system(size: 42, weight: .light))
                            .foregroundStyle(.secondary)
                    }
                }
                .frame(width: 176, height: 100)
                .background(Color.primary.opacity(0.06))
                .clipShape(RoundedRectangle(cornerRadius: 10))

                VStack(alignment: .leading, spacing: 7) {
                    Text(device.identity.name)
                        .font(.title3.weight(.semibold))

                    Text("USB Audio Interface")
                        .font(.subheadline)
                        .foregroundStyle(.secondary)
                }

                Spacer()

                VStack(alignment: .trailing, spacing: 8) {
                    statusIndicator(
                        title: "Connection",
                        state: device.connectionState.rawValue,
                        color: connectionColor
                    )

                    statusIndicator(
                        title: "USB Interface",
                        state: device.usbState.rawValue,
                        color: usbColor
                    )

                    statusIndicator(
                        title: "Driver",
                        state: device.driverState.rawValue,
                        color: driverColor
                    )
                }
            }

            Divider()

            HStack {
                Button {
                    device.checkUSBConnection()
                } label: {
                    Text("Check USB Connection")
                }
                .disabled(
                    device.interface6HandshakeInProgress ||
                    device.linuxBootStatusInProgress
                )

                Spacer()
            }

            Text(device.usbCheckMessage)
                .font(.caption)
                .foregroundStyle(.secondary)
                .textSelection(.enabled)
                .fixedSize(horizontal: false, vertical: true)
        }
        .padding(18)
        .background(panelBackground)
    }

    // MARK: - Audio Configuration

    private var audioPanel: some View {
        VStack(alignment: .leading, spacing: 18) {
            sectionHeading(
                "Audio Configuration",
                subtitle: "Hardware operating format"
            )

            Picker("", selection: $device.selectedSampleRate) {
                ForEach(Mbox2SampleRate.allCases, id: \.self) { rate in
                    Text(rate.rawValue).tag(rate)
                }
            }
            .labelsHidden()
            .pickerStyle(.segmented)

            Picker("", selection: $device.selectedBitDepth) {
                ForEach(Mbox2BitDepth.allCases, id: \.self) { depth in
                    Text(depth.rawValue).tag(depth)
                }
            }
            .labelsHidden()
            .pickerStyle(.segmented)

            Text("Preview controls only. Hardware changes are not yet available.")
                .font(.caption)
                .foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)
        }
        .padding(18)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(panelBackground)
    }

    // MARK: - Clock Configuration

    private var clockPanel: some View {
        VStack(alignment: .leading, spacing: 18) {
            sectionHeading(
                "Clock Source",
                subtitle: "Digital synchronisation"
            )

            Picker("", selection: $device.selectedClockSource) {
                ForEach(Mbox2ClockSource.allCases, id: \.self) { source in
                    Text(source.rawValue).tag(source)
                }
            }
            .labelsHidden()
            .pickerStyle(.segmented)

            Divider()

            VStack(alignment: .leading, spacing: 12) {
                Text("S/PDIF Lock")
                    .font(.subheadline.weight(.medium))

                HStack(spacing: 9) {
                    Circle()
                        .fill(spdifColor)
                        .frame(width: 10, height: 10)

                    Text(device.spdifState.rawValue)
                        .foregroundStyle(.secondary)

                    Spacer()
                }

                Text("Digital input synchronisation status will appear here.")
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    .fixedSize(horizontal: false, vertical: true)
            }

            Text("Preview controls only.")
                .font(.caption)
                .foregroundStyle(.secondary)
        }
        .padding(18)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(panelBackground)
    }

    // MARK: - Temporary Debug Section

    private var debugSection: some View {
        DisclosureGroup(isExpanded: $showDebugSection) {
            VStack(alignment: .leading, spacing: 20) {
                diagnosticsPanel
                coreAudioStreamInventoryPanel
                interface6HandshakePanel
                audioInterfaceDiagnosticsPanel
                pipeDiagnosticsPanel
            }
            .padding(.top, 12)
        } label: {
            sectionHeading(
                "Debug (temporary)",
                subtitle: "Engineering tests and raw diagnostics — intended to disappear before version 1.x"
            )
        }
        .padding(18)
        .background(panelBackground)
    }

    // MARK: - Diagnostics

    private var diagnosticsPanel: some View {
        VStack(alignment: .leading, spacing: 14) {
            sectionHeading(
                "Device Diagnostics",
                subtitle: "Hardware and driver information"
            )

            diagnosticRow("Device", value: device.identity.name)

            diagnosticRow(
                "Driver Version",
                value: device.driverState == .notInstalled
                    ? "Not installed"
                    : "Unknown"
            )

            diagnosticRow(
                "Firmware",
                value: device.firmwareVersion ?? device.firmwareState.rawValue
            )
            Button {
                device.testDeviceInterfaceOpen()
            } label: {
                Label("Test Device Open / Close", systemImage: "usb")
            }
            .buttonStyle(.bordered)

            Text(device.deviceInterfaceMessage)
                .font(.caption)
                .foregroundStyle(.secondary)
                .textSelection(.enabled)
                .fixedSize(horizontal: false, vertical: true)

            Button {
                copyAllDiagnostics()
            } label: {
                Label("Copy All Diagnostics", systemImage: "doc.on.doc")
            }
            .buttonStyle(.bordered)
        }
        .padding(18)
        .background(panelBackground)
    }


    // MARK: - Core Audio Stream Publication

    private var coreAudioStreamInventoryPanel: some View {
        VStack(alignment: .leading, spacing: 12) {
            sectionHeading(
                "Core Audio Stream Publication",
                subtitle: "Read-only comparison of the physical device and MboxDIY"
            )

            Text("The physical Digidesign Mbox 2 already appears in Audio MIDI Setup. This check determines whether Core Audio has actually published stream objects for it, and compares any MboxDIY virtual device separately.")
                .font(.caption)
                .foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)

            Button {
                device.inspectCoreAudioStreamPublication()
            } label: {
                Label("Inspect Core Audio Streams", systemImage: "waveform.path.ecg")
            }
            .buttonStyle(.bordered)

            Text(device.coreAudioInventoryMessage)
                .font(.system(.caption, design: .monospaced))
                .foregroundStyle(.secondary)
                .textSelection(.enabled)
                .fixedSize(horizontal: false, vertical: true)

            Text("READ-ONLY: queries Core Audio device names, stream IDs, stream directions and input/output buffer-channel counts. It does not start an audio device, create an IOProc, change settings, open USB interfaces or send USB requests.")
                .font(.caption2.weight(.medium))
                .foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)
        }
        .padding(18)
        .background(panelBackground)
    }

    // MARK: - Interface-6 Handshake Probe

    private var interface6HandshakePanel: some View {
        VStack(alignment: .leading, spacing: 12) {
            sectionHeading(
                "Interface-6 Readiness Experiment",
                subtitle: "One original Mac-driver request through interface 6; no polling"
            )

            Text("This experiment uses the already-open IOUSBLib interface-6 handle and ControlRequestTO pipe reference 0 (the device's default control endpoint). It does not open the parent USB device or interfaces 2, 4 or 5. The request is device-recipient (0xC0), even though the existing interface-6 handle supplies the control-request path.")
                .font(.caption)
                .foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)

            Text("SANDBOX CAVEAT: this app is sandboxed. Current Apple forum evidence suggests com.apple.security.device.usb may not authorize modern IOUSBHost framework clients. If the third check fails, compare it with “Test Device Open / Close” in the main diagnostics; failure alone does not prove that another driver owns the device.")
                .font(.caption)
                .foregroundStyle(.orange)
                .fixedSize(horizontal: false, vertical: true)

            Text("PLUG IN THE MBOX 2 BEFORE CONTINUING. This is not a read-only check: it sends one vendor-specific USB control request to the connected Mbox 2. It does not write firmware, reset the device, change its configuration, or open the streaming interfaces.")
                .font(.caption.weight(.semibold))
                .foregroundStyle(.orange)
                .fixedSize(horizontal: false, vertical: true)

            Text("TEST PROTOCOL: (1) capture a read-only USB/CoreAudio baseline; (2) initialise interface 6 using the normal open path; (3) send exactly one 0xC0/0x85 request with wValue=1, wIndex=1 and wLength=1; (4) record IOReturn, byte count, response, elapsed time, interface/service lifecycle and CoreAudio stream publication; (5) close interface 6 and take a second read-only snapshot. Do not run the Linux 18-byte query in the same pass.")
                .font(.caption)
                .foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)

            Text("STOP RULE: no retries or automatic follow-up requests. If the transfer returns kIOReturnNoDevice, the USB session changes, the device disappears, or the interface is lost, stop all USB activity and collect read-only evidence only. A response of 0x01 is the legacy driver's retry condition, not proof of readiness.")
                .font(.caption.weight(.semibold))
                .foregroundStyle(.orange)
                .fixedSize(horizontal: false, vertical: true)

            Button {
                isLinuxBootStatusProbeSelected = false
                isHostDeviceAccessProbeSelected = false
                showInterface6HandshakeConfirmation = true
            } label: {
                Label(
                    "Send One Original Mac Readiness Request",
                    systemImage: "waveform.path"
                )
            }
            .buttonStyle(.borderedProminent)
            .disabled(
                (device.usbState != .interfaceInitialised &&
                 device.usbState != .communicating) ||
                device.interface6HandshakeInProgress ||
                device.linuxBootStatusInProgress ||
                device.hostDeviceAccessInProgress
            )

            Text(device.interface6HandshakeMessage)
                .font(.caption)
                .foregroundStyle(.secondary)
                .textSelection(.enabled)
                .fixedSize(horizontal: false, vertical: true)

            Divider()

            Button {
                isLinuxBootStatusProbeSelected = true
                isHostDeviceAccessProbeSelected = false
                showInterface6HandshakeConfirmation = true
            } label: {
                Label(
                    "Read Linux 18-Byte Boot Status",
                    systemImage: "doc.text.magnifyingglass"
                )
            }
            .buttonStyle(.bordered)
            .disabled(
                (device.usbState != .interfaceInitialised &&
                 device.usbState != .communicating) ||
                device.interface6HandshakeInProgress ||
                device.linuxBootStatusInProgress ||
                device.hostDeviceAccessInProgress
            )

            Text(device.linuxBootStatusMessage)
                .font(.caption)
                .foregroundStyle(.secondary)
                .textSelection(.enabled)
                .fixedSize(horizontal: false, vertical: true)

            Divider()

            Button {
                isHostDeviceAccessProbeSelected = true
                isLinuxBootStatusProbeSelected = false
                showInterface6HandshakeConfirmation = true
            } label: {
                Label(
                    "Check Ordinary IOUSBHostDevice Access",
                    systemImage: "lock.open"
                )
            }
            .buttonStyle(.bordered)
            .disabled(
                (device.usbState != .interfaceInitialised &&
                 device.usbState != .communicating) ||
                device.interface6HandshakeInProgress ||
                device.linuxBootStatusInProgress ||
                device.hostDeviceAccessInProgress
            )

            Text(device.hostDeviceAccessMessage)
                .font(.caption)
                .foregroundStyle(.secondary)
                .textSelection(.enabled)
                .fixedSize(horizontal: false, vertical: true)
        }
        .padding(18)
        .background(panelBackground)
    }

    // MARK: - Audio Interface Diagnostics

    private var audioInterfaceDiagnosticsPanel: some View {
        VStack(alignment: .leading, spacing: 14) {
            sectionHeading(
                "Audio Interface Diagnostics",
                subtitle: "Read-only interface discovery and opening"
            )

            HStack {
                Button {
                    device.initialiseAudioInterfaces()
                } label: {
                    Text("Open Audio Interfaces")
                }
                .disabled(
                    device.usbState != .interfaceInitialised &&
                    device.usbState != .communicating
                )

                Spacer()

                Text("\(device.audioInterfaceResults.filter { $0.isOpen }.count)/3 open")
                    .font(.caption)
                    .foregroundStyle(.secondary)
            }

            Text(device.audioInterfaceMessage)
                .font(.caption)
                .foregroundStyle(.secondary)
                .textSelection(.enabled)
                .fixedSize(horizontal: false, vertical: true)

            ForEach(device.audioInterfaceResults) { result in
                Divider()

                HStack(alignment: .top, spacing: 10) {
                    Circle()
                        .fill(result.isOpen ? Color.green : Color.orange)
                        .frame(width: 8, height: 8)
                        .padding(.top, 4)

                    VStack(alignment: .leading, spacing: 4) {
                        Text("Interface \(result.interfaceNumber)")
                            .font(.subheadline.weight(.medium))

                        Text(result.message)
                            .font(.caption)
                            .foregroundStyle(.secondary)
                            .textSelection(.enabled)
                    }

                    Spacer()

                    Text(result.isOpen ? "Open" : "Unavailable")
                        .font(.caption.weight(.medium))
                        .foregroundStyle(result.isOpen ? .green : .orange)
                }
                .padding(.vertical, 3)
            }

            Text("This stage opens interfaces 2, 4 and 5 only. No USB data transfers or alternate-setting changes are performed.")
                .font(.caption2)
                .foregroundStyle(.tertiary)
                .fixedSize(horizontal: false, vertical: true)
        }
        .padding(18)
        .background(panelBackground)
    }

    // MARK: - Copy All Diagnostics

    private func copyAllDiagnostics() {
        let timestamp = ISO8601DateFormatter().string(from: Date())

        let pipeReport: String
        if device.interface6Pipes.isEmpty {
            pipeReport = "No pipe records available."
        } else {
            pipeReport = device.interface6Pipes.map { pipe in
                """
                Pipe reference: \(pipe.pipeReference)
                Endpoint address: \(pipe.endpointAddressDescription)
                Direction: \(pipe.directionDescription) (raw value \(pipe.direction))
                Transfer type: \(pipe.transferTypeDescription) (raw value \(pipe.transferType))
                Endpoint number: \(pipe.endpointNumber)
                Maximum packet size: \(pipe.maxPacketSize) bytes
                Interval: \(pipe.interval)
                """
            }.joined(separator: "\n\n")
        }

        let audioInterfaceReport: String
        if device.audioInterfaceResults.isEmpty {
            audioInterfaceReport = "No audio interface results available."
        } else {
            audioInterfaceReport = device.audioInterfaceResults.map { result in
                """
                Interface: \(result.interfaceNumber)
                Status: \(result.isOpen ? "Open" : "Unavailable")
                Result: \(result.message)
                """
            }.joined(separator: "\n\n")
        }

        let report = [
            "MBOX 2 CONTROL — COMPLETE DIAGNOSTIC REPORT",
            "Generated: \(timestamp)",
            "",
            "DEVICE",
            "Name: \(device.identity.name)",
            String(format: "USB Vendor ID: 0x%04X", device.identity.usbVendorID),
            String(format: "USB Product ID: 0x%04X", device.identity.usbProductID),
            "",
            "CONNECTION AND USB",
            "Connection state: \(device.connectionState.rawValue)",
            "USB state: \(device.usbState.rawValue)",
            "USB check result: \(device.usbCheckMessage)",
            "Pipe inspection result: \(device.pipeInspectionMessage)",
            "",
            "AUDIO INTERFACE DISCOVERY",
            "Result: \(device.audioInterfaceMessage)",
            "",
            "CORE AUDIO STREAM PUBLICATION (READ-ONLY)",
            device.coreAudioInventoryMessage,
            audioInterfaceReport,
            "",
            "DRIVER AND FIRMWARE",
            "Driver state: \(device.driverState.rawValue)",
            "Firmware state: \(device.firmwareState.rawValue)",
            "Firmware version: \(device.firmwareVersion ?? "Unknown")",
            "",
            "AUDIO CONFIGURATION (CURRENT UI SELECTIONS)",
            "Sample rate: \(device.selectedSampleRate.rawValue)",
            "Bit depth: \(device.selectedBitDepth.rawValue)",
            "Clock source: \(device.selectedClockSource.rawValue)",
            "S/PDIF state: \(device.spdifState.rawValue)",
            "",
            "INTERFACE 6 PIPE DETAILS",
            "Pipe count: \(device.interface6Pipes.count)",
            pipeReport,
            "",
            "END OF REPORT"
        ].joined(separator: "\n")

        let pasteboard = NSPasteboard.general
        pasteboard.clearContents()
        pasteboard.setString(report, forType: .string)
    }

    // MARK: - Interface 6 Pipe Diagnostics

    private var pipeDiagnosticsPanel: some View {
        VStack(alignment: .leading, spacing: 14) {
            sectionHeading(
                "Interface 6 Pipe Diagnostics",
                subtitle: "Read-only USB endpoint inspection"
            )

            HStack {
                Button {
                    device.inspectInterface6Pipes()
                } label: {
                    Text("Inspect USB Pipes")
                }
                .disabled(
                    device.usbState != .interfaceInitialised &&
                    device.usbState != .communicating
                )

                Spacer()

                Text("\(device.interface6Pipes.count) pipes")
                    .font(.caption)
                    .foregroundStyle(.secondary)
            }

            Text(device.pipeInspectionMessage)
                .font(.caption)
                .foregroundStyle(.secondary)
                .textSelection(.enabled)
                .fixedSize(horizontal: false, vertical: true)

            HStack {
                Button {
                    device.readInterface6BulkInOnce()
                } label: {
                    Text("Read 16 Bytes Once")
                }
                .disabled(
                    device.usbState != .interfaceInitialised &&
                    device.usbState != .communicating
                )
                Spacer()
            }
            Text(device.bulkReadMessage)
                .font(.caption)
                .foregroundStyle(.secondary)
                .textSelection(.enabled)
                .fixedSize(horizontal: false, vertical: true)
            ForEach(device.interface6Pipes) { pipe in
                Divider()

                VStack(alignment: .leading, spacing: 8) {
                    Text("Pipe \(pipe.pipeReference)  ·  \(pipe.endpointAddressDescription)")
                        .font(.subheadline.weight(.medium))

                    HStack {
                        pipeDetail("Direction", pipe.directionDescription)
                        Spacer()
                        pipeDetail("Transfer", pipe.transferTypeDescription)
                    }

                    HStack {
                        pipeDetail("Max packet", "\(pipe.maxPacketSize) bytes")
                        Spacer()
                        pipeDetail("Interval", "\(pipe.interval)")
                    }
                }
                .padding(.vertical, 4)
            }

            Text("Interval is the raw USB descriptor value. Inspection reads pipe properties only; no USB data is transferred.")
                .font(.caption2)
                .foregroundStyle(.tertiary)
                .fixedSize(horizontal: false, vertical: true)
        }
        .padding(18)
        .background(panelBackground)
    }

    private func pipeDetail(_ title: String, _ value: String) -> some View {
        VStack(alignment: .leading, spacing: 3) {
            Text(title)
                .font(.caption)
                .foregroundStyle(.secondary)

            Text(value)
                .font(.system(.caption, design: .monospaced))
        }
    }

    // MARK: - Status Colours

    private var connectionColor: Color {
        switch device.connectionState {
        case .detected:
            return .green
        case .notDetected:
            return .secondary
        case .unavailable:
            return .orange
        }
    }

    private var usbColor: Color {
        switch device.usbState {
        case .interfaceInitialised, .communicating:
            return .green
        case .notCommunicating:
            return .orange
        case .unknown:
            return .secondary
        }
    }

    private var driverColor: Color {
        switch device.driverState {
        case .installed:
            return .green
        case .inactive, .notInstalled:
            return .orange
        case .unknown:
            return .secondary
        }
    }

    private var spdifColor: Color {
        switch device.spdifState {
        case .locked:
            return .green
        case .unlocked:
            return .orange
        case .unknown, .unavailable:
            return .secondary
        }
    }

    // MARK: - Reusable Components

    private var panelBackground: some ShapeStyle {
        Color.primary.opacity(0.035)
    }

    private func sectionHeading(
        _ title: String,
        subtitle: String
    ) -> some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(title)
                .font(.headline)

            Text(subtitle)
                .font(.caption)
                .foregroundStyle(.secondary)
        }
    }

    private func statusIndicator(
        title: String,
        state: String,
        color: Color
    ) -> some View {
        VStack(alignment: .trailing, spacing: 4) {
            Text(title)
                .font(.caption)
                .foregroundStyle(.secondary)

            HStack(spacing: 6) {
                Circle()
                    .fill(color)
                    .frame(width: 7, height: 7)

                Text(state)
                    .font(.caption.weight(.medium))
            }
        }
    }

    private func diagnosticRow(
        _ title: String,
        value: String
    ) -> some View {
        HStack {
            Text(title)
                .foregroundStyle(.secondary)

            Spacer()

            Text(value)
                .font(.system(.caption, design: .monospaced))
        }
        .font(.subheadline)
    }

    // MARK: - Footer

    private var footer: some View {
        let info = Bundle.main.infoDictionary ?? [:]
        let version = info["CFBundleShortVersionString"] as? String ?? "0.1"
        let build = info["CFBundleVersion"] as? String ?? "?"

        return HStack {
            Spacer()

            Text("Development Build · \(version) · Build \(build)")
                .font(.caption)
                .foregroundStyle(.secondary)
        }
        .padding(.horizontal, 24)
        .padding(.vertical, 12)
    }
}
