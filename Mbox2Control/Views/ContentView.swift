import SwiftUI
import AppKit

private enum Mbox2AppTab: Hashable {
    case overview
    case audio
    case preferences
    case diagnostics
}

private enum HardwareConfirmation: String, Identifiable {
    case inspectInterface6
    case interface6Handshake
    case noMatchHandoff
    case cooperativeAudioOpen
    case postHandoffAudioOpenProbe
    case restoreNormalMatching
    case parentDeviceAccess
    case linuxBootStatus

    var id: String { rawValue }

    var title: String {
        switch self {
        case .inspectInterface6:
            return "Inspect Mbox 2 USB interface"
        case .interface6Handshake:
            return "Send one original Mbox 2 readiness request"
        case .noMatchHandoff:
            return "Confirm no-match configuration handoff"
        case .cooperativeAudioOpen:
            return "Test cooperative ordinary USB interface access"
        case .postHandoffAudioOpenProbe:
            return "Test ordinary host and legacy interface access"
        case .restoreNormalMatching:
            return "Restore normal macOS interface matching"
        case .parentDeviceAccess:
            return "Test ordinary USB parent access"
        case .linuxBootStatus:
            return "Read the separate 18-byte boot-status response"
        }
    }

    var message: String {
        switch self {
        case .inspectInterface6:
            return "PLUG IN THE MBOX 2 BEFORE CONTINUING. This opens and retains an ordinary user-space handle to interface 6 so the lower-disruption diagnostic can use its control pipe. It does not open the audio interfaces, send a request, change configuration, reset, capture, or seize the device."
        case .interface6Handshake:
            return "PLUG IN THE MBOX 2 BEFORE CONTINUING. This sends exactly one vendor-specific IN request (0xC0/0x85, wValue=1, wIndex=1, length=1) through the already-open interface-6 handle. It may affect device startup state. No polling, reset, configuration change, or audio-interface open is performed. A reply of 0x01 means retry/loading, not ready."
        case .noMatchHandoff:
            return "PLUG IN THE MBOX 2 BEFORE CONTINUING. This is a state-changing test. The app closes its own USB interface handles, opens an ordinary IOUSBHostDevice client (options=none), and sends SET_CONFIGURATION(1) with matchInterfaces=false. macOS terminates the existing child-interface services, including Apple's current audio-interface clients. The app then takes an immediate registry snapshot; it does not open replacement interfaces or start audio. The Mbox may disappear from CoreAudio until normal matching is separately restored or the device is reconnected. No automatic restoration, capture, seize, reset, or fallback is attempted."
        case .cooperativeAudioOpen:
            return "PLUG IN THE MBOX 2 BEFORE CONTINUING. This is a cooperative, ordinary-open diagnostic. It registers for IOKit service notifications, makes one IOUSBHostInterface open attempt with options=none on interfaces 2, 4 and 5, and waits briefly for a service WasClosed notification. It retries exactly once only if that notification arrives. No seize/capture option, SET_CONFIGURATION, alternate-setting change, pipe creation, endpoint transfer or reset is used. If Apple's USB audio service chooses to release an idle interface, its Core Audio device may briefly disappear. The app holds a successful test handle for up to 500 ms to observe any additional open attempt, then destroys it. Each interface is handled independently; an unavailable interface does not prevent the remaining interfaces from being inspected. No repeated polling or escalation is performed."
        case .postHandoffAudioOpenProbe:
            return "PLUG IN THE MBOX 2 BEFORE CONTINUING. This is available only after this app has successfully completed the no-match handoff. It first closes any audio-interface handles already held by this app. For interfaces 2, 4 and 5 in order, it creates an ordinary IOUSBHostInterface object with no capture/seize options and immediately destroys it; this is the exact interface API required by the new pipe transport. It then tests the separate legacy IOUSBLib path using ordinary USBInterfaceOpen followed by USBInterfaceClose. It sends no endpoint data, selects no alternate setting, does not change configuration or reset the device, and never uses seize/capture. It tests both API families on the current interface, then stops before moving to the next interface if either path fails. There is no escalation."
        case .restoreNormalMatching:
            return "PLUG IN THE MBOX 2 BEFORE CONTINUING. This separately sends SET_CONFIGURATION(1) with matchInterfaces=true to request normal macOS interface matching again. It is also state-changing and may reattach Apple's USB audio driver. It does not prove that CoreAudio streams will appear. No seize/capture fallback is used."
        case .parentDeviceAccess:
            return "PLUG IN THE MBOX 2 BEFORE CONTINUING. This creates an ordinary IOUSBHostDevice client with options=none and immediately destroys it. It sends no USB request and does not change configuration, open an interface, capture, or seize the device."
        case .linuxBootStatus:
            return "PLUG IN THE MBOX 2 BEFORE CONTINUING. This sends one separate vendor-specific IN request (0xC0/0x85, wValue=1, wIndex=0, length=18). This is the Linux boot-status form, not the original Mac driver's one-byte request. It is a single request with no polling, reset, configuration change, or audio-interface open."
        }
    }
}

struct ContentView: View {
    @State private var device = Mbox2Device()
    @State private var selectedTab: Mbox2AppTab = .overview
    @State private var pendingConfirmation: HardwareConfirmation?

    private var mboxImage: NSImage? {
        let url = Bundle.main.url(forResource: "Mbox2", withExtension: "png")
            ?? Bundle.main.url(
                forResource: "Mbox2",
                withExtension: "png",
                subdirectory: "Resources"
            )
        guard let url else { return nil }
        return NSImage(contentsOf: url)
    }

    var body: some View {
        TabView(selection: $selectedTab) {
            overviewTab
                .tabItem { Label("Overview", systemImage: "waveform") }
                .tag(Mbox2AppTab.overview)

            audioTab
                .tabItem { Label("Audio", systemImage: "slider.horizontal.3") }
                .tag(Mbox2AppTab.audio)

            preferencesTab
                .tabItem { Label("Preferences", systemImage: "gearshape") }
                .tag(Mbox2AppTab.preferences)

            diagnosticsTab
                .tabItem { Label("Diagnostics", systemImage: "stethoscope") }
                .tag(Mbox2AppTab.diagnostics)
        }
        .frame(minWidth: 820, minHeight: 650)
        .background(Color(nsColor: .windowBackgroundColor))
        .alert(item: $pendingConfirmation) { confirmation in
            Alert(
                title: Text(confirmation.title),
                message: Text(confirmation.message),
                primaryButton: .destructive(Text("Continue")) {
                    run(confirmation)
                },
                secondaryButton: .cancel()
            )
        }
    }

    // MARK: - Overview

    private var overviewTab: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 22) {
                pageHeading(
                    "mBox 2 Control",
                    subtitle: "A focused companion for the original Digidesign Mbox 2."
                )

                hardwareCard

                VStack(alignment: .leading, spacing: 12) {
                    sectionHeading("Current status", subtitle: "Only verified states are shown as active.")
                    HStack(spacing: 12) {
                        statusCard(
                            title: "USB connection",
                            value: device.connectionState.rawValue,
                            detail: device.usbCheckMessage,
                            color: connectionColor
                        )
                        statusCard(
                            title: "USB interface",
                            value: device.usbState.rawValue,
                            detail: "Interface 6 access is not the same as working audio.",
                            color: usbColor
                        )
                        statusCard(
                            title: "CoreAudio",
                            value: "Not available",
                            detail: "No valid Mbox 2 input/output streams have been verified.",
                            color: .secondary
                        )
                    }
                }

                HStack(spacing: 12) {
                    Label("Driver service not installed", systemImage: "minus.circle")
                    Spacer()
                    Label("Audio engine not yet operational", systemImage: "waveform.slash")
                }
                .font(.caption)
                .foregroundStyle(.secondary)
                .padding(16)
                .background(panelBackground, in: RoundedRectangle(cornerRadius: 12))

                VStack(alignment: .leading, spacing: 10) {
                    sectionHeading("Target capability", subtitle: "Design requirements, not a claim of current operation.")
                    HStack(spacing: 10) {
                        targetPill("4 inputs")
                        targetPill("2 outputs")
                        targetPill("24-bit capture required")
                        targetPill("44.1 / 48 kHz")
                    }
                    Text("The project is working toward a non-seizing user-space USB service, shared-memory audio transport and CoreAudio plug-in. The ownership and device-readiness path remains under investigation.")
                        .font(.callout)
                        .foregroundStyle(.secondary)
                        .fixedSize(horizontal: false, vertical: true)
                }

                HStack {
                    Button {
                        device.checkDevicePresence()
                    } label: {
                        Label("Check device presence", systemImage: "magnifyingglass")
                    }
                    .buttonStyle(.borderedProminent)

                    Button {
                        pendingConfirmation = .inspectInterface6
                    } label: {
                        Label("Open interface 6", systemImage: "usb")
                    }
                    .buttonStyle(.bordered)
                    .disabled(device.noMatchHandoffInProgress || device.normalMatchingRestoreInProgress)

                    Button {
                        selectedTab = .diagnostics
                    } label: {
                        Label("Diagnostics", systemImage: "stethoscope")
                    }
                    .buttonStyle(.bordered)
                }
            }
            .padding(24)
            .frame(maxWidth: 1120, alignment: .leading)
            .frame(maxWidth: .infinity)
        }
    }

    private var hardwareCard: some View {
        HStack(spacing: 22) {
            Group {
                if let image = mboxImage {
                    Image(nsImage: image)
                        .resizable()
                        .scaledToFit()
                } else {
                    Image(systemName: "waveform")
                        .font(.system(size: 54, weight: .light))
                        .foregroundStyle(.secondary)
                }
            }
            .frame(width: 190, height: 112)
            .background(Color.primary.opacity(0.055), in: RoundedRectangle(cornerRadius: 10))

            VStack(alignment: .leading, spacing: 7) {
                Text(device.identity.name)
                    .font(.title2.weight(.semibold))
                Text("Original full-size USB audio interface")
                    .foregroundStyle(.secondary)
                Text("VID 0x0DBA  ·  PID 0x3000")
                    .font(.system(.caption, design: .monospaced))
                    .foregroundStyle(.secondary)
            }

            Spacer()

            VStack(alignment: .trailing, spacing: 7) {
                statusLine("Connection", device.connectionState.rawValue, color: connectionColor)
                statusLine("USB access", device.usbState.rawValue, color: usbColor)
                statusLine("Driver", device.driverState.rawValue, color: .secondary)
            }
        }
        .padding(20)
        .background(panelBackground, in: RoundedRectangle(cornerRadius: 14))
    }

    // MARK: - Audio

    private var audioTab: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 22) {
                pageHeading(
                    "Audio",
                    subtitle: "The intended Mbox 2 channel layout and current implementation status."
                )

                HStack(alignment: .top, spacing: 14) {
                    channelCard(
                        title: "Inputs",
                        count: "4",
                        rows: [
                            ("1–2", "Analogue inputs"),
                            ("3–4", "S/PDIF RCA inputs")
                        ]
                    )
                    channelCard(
                        title: "Outputs",
                        count: "2",
                        rows: [
                            ("1–2", "Analogue outputs"),
                            ("", "S/PDIF output mirrors analogue output")
                        ]
                    )
                }

                VStack(alignment: .leading, spacing: 12) {
                    sectionHeading("Default USB stream profile", subtitle: "Decoded from the original driver's Internal-clock configuration; not yet running on this Mac.")
                    capabilityRow("Playback", "Interface 2 · alt 3 · endpoint 0x03 OUT")
                    capabilityRow("Playback feedback", "Endpoint 0x83 IN · separate from audio data")
                    capabilityRow("Analogue capture 1–2", "Interface 4 · alt 3 · endpoint 0x85 IN")
                    capabilityRow("S/PDIF capture 3–4", "Interface 5 · alt 3 · endpoint 0x86 IN")
                    capabilityRow("Interface 3", "Disabled in the default profile (alternate output/AC3 path)")
                }
                .padding(18)
                .background(panelBackground, in: RoundedRectangle(cornerRadius: 12))

                VStack(alignment: .leading, spacing: 12) {
                    sectionHeading("Format requirements", subtitle: "Protocol targets; not yet exposed as working CoreAudio streams.")
                    capabilityRow("Capture format", "Packed signed 24-bit big-endian")
                    capabilityRow("Sample rates", "44.1 kHz and 48 kHz")
                    capabilityRow("Default clock", "Internal · 48 kHz")
                    capabilityRow("External clock", "S/PDIF — later validation")
                }
                .padding(18)
                .background(panelBackground, in: RoundedRectangle(cornerRadius: 12))

                Label("No active audio streams are currently verified.", systemImage: "info.circle")
                    .font(.callout.weight(.medium))
                    .foregroundStyle(.secondary)
                    .padding(16)
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .background(Color.orange.opacity(0.08), in: RoundedRectangle(cornerRadius: 10))
            }
            .padding(24)
            .frame(maxWidth: 1000, alignment: .leading)
            .frame(maxWidth: .infinity)
        }
    }

    // MARK: - Preferences

    private var preferencesTab: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 22) {
                pageHeading(
                    "Preferences",
                    subtitle: "Only implemented settings will appear here."
                )

                VStack(alignment: .leading, spacing: 12) {
                    Label("No active hardware preferences yet", systemImage: "gearshape")
                        .font(.headline)
                    Text("The previous sample-rate, bit-depth and clock selectors were previews, not working controls. They have been removed so they cannot be mistaken for settings that change the Mbox.")
                        .foregroundStyle(.secondary)
                    Divider()
                    capabilityRow("Sample-rate options under investigation", "44.1 / 48 kHz")
                    capabilityRow("Default clock path", "Internal")
                    capabilityRow("S/PDIF clock selection", "Not implemented")
                    capabilityRow("Capture depth", "24-bit is mandatory")
                }
                .padding(20)
                .background(panelBackground, in: RoundedRectangle(cornerRadius: 12))

                Text("Preferences will be added when the USB service and CoreAudio layer can report and apply the corresponding hardware state.")
                    .font(.callout)
                    .foregroundStyle(.secondary)

                VStack(alignment: .leading, spacing: 8) {
                    sectionHeading("Local build security", subtitle: "Development build information.")
                    Text("This app is not sandboxed and is ad-hoc signed for local use. It does not require root, a paid Apple Developer membership, a kernel extension or a DriverKit extension. Because it is unsandboxed, only run a build you trust.")
                        .font(.callout)
                        .foregroundStyle(.secondary)
                        .fixedSize(horizontal: false, vertical: true)
                }
                .padding(18)
                .background(panelBackground, in: RoundedRectangle(cornerRadius: 12))
            }
            .padding(24)
            .frame(maxWidth: 900, alignment: .leading)
            .frame(maxWidth: .infinity)
        }
    }

    // MARK: - Diagnostics

    private var diagnosticsTab: some View {
        ScrollView {
            VStack(alignment: .leading, spacing: 22) {
                pageHeading(
                    "Diagnostics",
                    subtitle: "Engineering tests are kept separate from everyday device controls."
                )

                ownershipDiagnostics

                VStack(alignment: .leading, spacing: 12) {
                    sectionHeading(
                        "Core Audio stream publication",
                        subtitle: "Read-only inspection of the physical Mbox and any MboxDIY virtual device."
                    )
                    Text("The physical Digidesign Mbox 2 already appears in Audio MIDI Setup. This check determines whether Core Audio has published usable stream objects and channel configurations. It does not open USB interfaces or start audio.")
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
                    Text("READ-ONLY: Core Audio property queries only. No IOProc, device start, format change, USB open, or USB request.")
                        .font(.caption2.weight(.medium))
                        .foregroundStyle(.secondary)
                }
                .padding(18)
                .background(panelBackground, in: RoundedRectangle(cornerRadius: 12))


                VStack(alignment: .leading, spacing: 12) {
                    sectionHeading("USB observations", subtitle: "Manual, non-seizing access checks.")
                    diagnosticAction(
                        title: "Direct interface-child registry snapshot",
                        detail: device.directInterfaceSnapshotMessage,
                        buttonTitle: "Refresh registry snapshot",
                        disabled: device.connectionState != .detected ||
                            device.directInterfaceSnapshotInProgress ||
                            device.noMatchHandoffInProgress ||
                            device.cooperativeInterfaceOpenInProgress ||
                            device.normalMatchingRestoreInProgress
                    ) {
                        device.refreshDirectInterfaceSnapshot()
                    }

                    Divider()

                    diagnosticAction(
                        title: "Ordinary parent-device access",
                        detail: device.hostDeviceAccessMessage,
                        buttonTitle: "Open and close parent session",
                        disabled: device.hostDeviceAccessInProgress ||
                            device.noMatchHandoffInProgress ||
                            device.normalMatchingRestoreInProgress
                    ) {
                        pendingConfirmation = .parentDeviceAccess
                    }

                    Divider()

                    diagnosticAction(
                        title: "Interface 6 pipe inspection",
                        detail: device.pipeInspectionMessage,
                        buttonTitle: "Inspect interface 6 pipes",
                        disabled: (device.usbState != .interfaceInitialised &&
                            device.usbState != .communicating) ||
                            device.noMatchHandoffInProgress ||
                            device.normalMatchingRestoreInProgress
                    ) {
                        device.inspectInterface6Pipes()
                    }

                    if !device.interface6Pipes.isEmpty {
                        ForEach(device.interface6Pipes) { pipe in
                            HStack {
                                Text("Pipe \(pipe.pipeReference) · \(pipe.endpointAddressDescription)")
                                    .font(.system(.caption, design: .monospaced))
                                Spacer()
                                Text("\(pipe.transferTypeDescription), \(pipe.maxPacketSize) bytes")
                                    .font(.caption)
                                    .foregroundStyle(.secondary)
                            }
                        }
                    }
                }
                .padding(18)
                .background(panelBackground, in: RoundedRectangle(cornerRadius: 12))

                VStack(alignment: .leading, spacing: 12) {
                    sectionHeading("Protocol comparison", subtitle: "Kept separate from the original Mavericks handshake.")
                    diagnosticAction(
                        title: "Linux 18-byte boot-status request",
                        detail: device.linuxBootStatusMessage,
                        buttonTitle: "Read one 18-byte response",
                        disabled: (device.usbState != .interfaceInitialised &&
                            device.usbState != .communicating) ||
                            device.noMatchHandoffInProgress ||
                            device.normalMatchingRestoreInProgress
                    ) {
                        pendingConfirmation = .linuxBootStatus
                    }
                    Text("Linux uses wIndex=0 and an 18-byte response. The original Mac driver uses wIndex=1 and expects one byte. These are different protocol variants and their results must not be conflated.")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                }
                .padding(18)
                .background(panelBackground, in: RoundedRectangle(cornerRadius: 12))

                VStack(alignment: .leading, spacing: 12) {
                    sectionHeading("Fallback research", subtitle: "Research status only — no firmware or system modification controls.")
                    capabilityRow("Stock firmware 1.43", "Static analysis pending")
                    capabilityRow("Custom firmware", "Fallback feasibility research")
                    capabilityRow("EEPROM / firmware writing", "Not available in this app")
                    capabilityRow("DriverKit", "Last resort only")
                    Text("DriverKit is retained as a contingency, not an active implementation path. It will be reconsidered only after the user-space route and firmware options have been exhausted. No paid Apple Developer membership is assumed.")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                }
                .padding(18)
                .background(panelBackground, in: RoundedRectangle(cornerRadius: 12))

                HStack {
                    Button {
                        copyDiagnosticReport()
                    } label: {
                        Label("Copy diagnostic report", systemImage: "doc.on.doc")
                    }
                    .buttonStyle(.borderedProminent)
                    Spacer()
                    Text("No tests run automatically.")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                }
            }
            .padding(24)
            .frame(maxWidth: 1120, alignment: .leading)
            .frame(maxWidth: .infinity)
        }
    }

    private var ownershipDiagnostics: some View {
        VStack(alignment: .leading, spacing: 16) {
            sectionHeading(
                "USB ownership paths",
                subtitle: "Two separate experiments. Neither uses seize or capture."
            )

            VStack(alignment: .leading, spacing: 10) {
                HStack {
                    Text("Prepare")
                        .font(.subheadline.weight(.semibold))
                    Spacer()
                    Text("Ordinary access only")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                }
                Text("Path A requires interface 6 to be open. This step is separate from the read-only presence check and is never run automatically.")
                    .font(.callout)
                    .foregroundStyle(.secondary)
                Button {
                    pendingConfirmation = .inspectInterface6
                } label: {
                    Label("Open interface 6 for path A", systemImage: "usb")
                }
                .buttonStyle(.bordered)
                .disabled(
                    device.connectionState != .detected ||
                    device.noMatchHandoffInProgress ||
                    device.cooperativeInterfaceOpenInProgress ||
                    device.normalMatchingRestoreInProgress
                )

                Divider()

                HStack {
                    Text("A")
                        .font(.caption.weight(.bold))
                        .foregroundStyle(.white)
                        .frame(width: 24, height: 24)
                        .background(Color.accentColor, in: Circle())
                    Text("Interface-6 one-shot readiness request")
                        .font(.headline)
                    Spacer()
                    Text("Lower disruption")
                        .font(.caption)
                        .foregroundStyle(.secondary)
                }
                Text("Uses the already-open interface-6 control pipe to send the original Mavericks request once. It does not deliberately reconfigure the device or open the audio interfaces.")
                    .font(.callout)
                    .foregroundStyle(.secondary)
                Button {
                    pendingConfirmation = .interface6Handshake
                } label: {
                    Label("Send original one-byte request", systemImage: "waveform.path")
                }
                .buttonStyle(.borderedProminent)
                .disabled(
                    (device.usbState != .interfaceInitialised &&
                     device.usbState != .communicating) ||
                    device.noMatchHandoffInProgress ||
                    device.cooperativeInterfaceOpenInProgress ||
                    device.normalMatchingRestoreInProgress
                )
                Text(device.interface6HandshakeMessage)
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    .textSelection(.enabled)
                    .fixedSize(horizontal: false, vertical: true)
                Text("Interpretation: 0x01 is the original driver's retry/loading response, not a ready signal.")
                    .font(.caption2)
                    .foregroundStyle(.secondary)
            }
            .padding(14)
            .background(Color.primary.opacity(0.025), in: RoundedRectangle(cornerRadius: 10))

            Divider()

            VStack(alignment: .leading, spacing: 10) {
                HStack {
                    Text("B")
                        .font(.caption.weight(.bold))
                        .foregroundStyle(.white)
                        .frame(width: 24, height: 24)
                        .background(Color.green, in: Circle())
                    Text("Cooperative ordinary-open request")
                        .font(.headline)
                    Spacer()
                    Text("No seize / no reconfiguration")
                        .font(.caption.weight(.semibold))
                        .foregroundStyle(.green)
                }
                Text("Makes one normal IOUSBHostInterface open attempt with options=0 on interfaces 2, 4 and 5. IOKit may notify the existing owner that another client is attempting to open the interface. The diagnostic records if another client uses the kIOServiceSeize flag (0x1), but never uses that flag itself. If the existing owner voluntarily closes, the app may observe WasClosed and retry once; the notification itself does not identify which client closed. This is the least disruptive ownership experiment currently identified; it may briefly interrupt Apple's USB audio service if that service chooses to release an idle interface. A successful test handle is held for up to 500 ms while watching for another open attempt, then destroyed. This is a short retention observation, not proof of long-term ownership.")
                    .font(.callout)
                    .foregroundStyle(.secondary)
                Button {
                    pendingConfirmation = .cooperativeAudioOpen
                } label: {
                    Label("Test cooperative ordinary open", systemImage: "hand.raised")
                }
                .buttonStyle(.bordered)
                .disabled(
                    device.connectionState != .detected ||
                    device.cooperativeInterfaceOpenInProgress ||
                    device.audioInterfaceOpenProbeInProgress ||
                    device.noMatchHandoffInProgress ||
                    device.normalMatchingRestoreInProgress ||
                    device.interface6HandshakeInProgress ||
                    device.linuxBootStatusInProgress ||
                    device.hostDeviceAccessInProgress ||
                    device.noMatchHandoffSucceeded
                )
                Text(device.cooperativeInterfaceOpenMessage)
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    .textSelection(.enabled)
                    .fixedSize(horizontal: false, vertical: true)
                ForEach(device.cooperativeInterfaceOpenResults) { result in
                    HStack(alignment: .top, spacing: 8) {
                        Image(systemName: result.succeeded ? "checkmark.circle" : "exclamationmark.triangle")
                            .foregroundStyle(result.succeeded ? .green : .orange)
                        Text("Interface \(result.interfaceNumber): \(result.message)")
                            .font(.caption)
                            .textSelection(.enabled)
                    }
                }
            }
            .padding(14)
            .background(Color.green.opacity(0.035), in: RoundedRectangle(cornerRadius: 10))

            Divider()

            VStack(alignment: .leading, spacing: 10) {
                HStack {
                    Text("C")
                        .font(.caption.weight(.bold))
                        .foregroundStyle(.white)
                        .frame(width: 24, height: 24)
                        .background(Color.orange, in: Circle())
                    Text("No-match configuration handoff")
                        .font(.headline)
                    Spacer()
                    Text("State-changing")
                        .font(.caption.weight(.semibold))
                        .foregroundStyle(.orange)
                }
                Text("Uses an ordinary IOUSBHostDevice session and requests configuration 1 with interface matching disabled. This sends SET_CONFIGURATION and terminates existing child-interface services, including Apple's current audio interfaces. The app records a before/after registry snapshot but does not open replacement interfaces or start streaming.")
                    .font(.callout)
                    .foregroundStyle(.secondary)
                Button(role: .destructive) {
                    pendingConfirmation = .noMatchHandoff
                } label: {
                    Label("Run no-match handoff test", systemImage: "arrow.left.arrow.right")
                }
                .buttonStyle(.bordered)
                .disabled(
                    device.connectionState != .detected ||
                    device.noMatchHandoffInProgress ||
                    device.cooperativeInterfaceOpenInProgress ||
                    device.audioInterfaceOpenProbeInProgress ||
                    device.normalMatchingRestoreInProgress ||
                    device.interface6HandshakeInProgress ||
                    device.linuxBootStatusInProgress ||
                    device.hostDeviceAccessInProgress
                )
                Text(device.noMatchHandoffMessage)
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    .textSelection(.enabled)
                    .fixedSize(horizontal: false, vertical: true)

                Divider()

                Text("Ordinary audio-interface access")
                    .font(.subheadline.weight(.semibold))
                Text("After a successful no-match handoff, this first closes any audio-interface handles already held by this app. It then tests modern IOUSBHostInterface open/destroy, followed by legacy IOUSBLib ordinary open/close, for interfaces 2, 4 and 5 in order. The modern test is the critical prerequisite for the new IOUSBHostPipe transport. No endpoint transfer is sent.")
                    .font(.callout)
                    .foregroundStyle(.secondary)
                Button {
                    pendingConfirmation = .postHandoffAudioOpenProbe
                } label: {
                    Label("Probe host + legacy interface access", systemImage: "lock.open")
                }
                .buttonStyle(.bordered)
                .disabled(
                    !device.noMatchHandoffSucceeded ||
                    device.audioInterfaceOpenProbeInProgress ||
                    device.cooperativeInterfaceOpenInProgress ||
                    device.noMatchHandoffInProgress ||
                    device.normalMatchingRestoreInProgress
                )
                Text(device.audioInterfaceOpenProbeMessage)
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    .textSelection(.enabled)
                    .fixedSize(horizontal: false, vertical: true)
                ForEach(device.audioInterfaceOpenProbeResults) { result in
                    HStack(alignment: .top, spacing: 8) {
                        Image(systemName: result.succeeded ? "checkmark.circle" : "exclamationmark.triangle")
                            .foregroundStyle(result.succeeded ? .green : .orange)
                        Text("Interface \(result.interfaceNumber): \(result.message)")
                            .font(.caption)
                            .textSelection(.enabled)
                    }
                }

                Divider()

                Text("Normal macOS hand-back")
                    .font(.subheadline.weight(.semibold))
                Text("A separate operation requests configuration 1 with interface matching enabled. It may reattach Apple's audio driver, but does not guarantee CoreAudio streams.")
                    .font(.callout)
                    .foregroundStyle(.secondary)
                Button {
                    pendingConfirmation = .restoreNormalMatching
                } label: {
                    Label("Restore normal interface matching", systemImage: "arrow.uturn.backward")
                }
                .buttonStyle(.bordered)
                .disabled(
                    device.connectionState != .detected ||
                    device.normalMatchingRestoreInProgress ||
                    device.noMatchHandoffInProgress ||
                    device.cooperativeInterfaceOpenInProgress ||
                    device.audioInterfaceOpenProbeInProgress ||
                    device.interface6HandshakeInProgress ||
                    device.linuxBootStatusInProgress ||
                    device.hostDeviceAccessInProgress
                )
                Text(device.normalMatchingRestoreMessage)
                    .font(.caption)
                    .foregroundStyle(.secondary)
                    .textSelection(.enabled)
                    .fixedSize(horizontal: false, vertical: true)
            }
            .padding(14)
            .background(Color.orange.opacity(0.045), in: RoundedRectangle(cornerRadius: 10))
        }
        .padding(18)
        .background(panelBackground, in: RoundedRectangle(cornerRadius: 12))
    }

    // MARK: - Confirmation Actions

    private func run(_ confirmation: HardwareConfirmation) {
        switch confirmation {
        case .inspectInterface6:
            device.checkUSBConnection()
        case .interface6Handshake:
            device.testInterface6FirmwareHandshake()
        case .noMatchHandoff:
            device.testNoMatchConfigurationHandoff()
        case .cooperativeAudioOpen:
            device.testCooperativeAudioInterfaceOpen()
        case .postHandoffAudioOpenProbe:
            device.testPostHandoffAudioInterfaceOpenClose()
        case .restoreNormalMatching:
            device.restoreNormalInterfaceMatching()
        case .parentDeviceAccess:
            device.testIOUSBHostDeviceAccess()
        case .linuxBootStatus:
            device.testInterface6LinuxBootStatus()
        }
    }

    // MARK: - Diagnostic Export

    private func copyDiagnosticReport() {
        let timestamp = ISO8601DateFormatter().string(from: Date())
        let pipeLines = device.interface6Pipes.map { pipe in
            "Pipe \(pipe.pipeReference): \(pipe.endpointAddressDescription), \(pipe.directionDescription), \(pipe.transferTypeDescription), max packet \(pipe.maxPacketSize), interval \(pipe.interval)"
        }
        let report = [
            "MBOX 2 CONTROL DIAGNOSTIC REPORT",
            "Generated: \(timestamp)",
            "",
            "DEVICE",
            "Name: \(device.identity.name)",
            String(format: "VID: 0x%04X", device.identity.usbVendorID),
            String(format: "PID: 0x%04X", device.identity.usbProductID),
            "",
            "STATUS",
            "Connection: \(device.connectionState.rawValue)",
            "USB: \(device.usbState.rawValue)",
            "Driver: \(device.driverState.rawValue)",
            "Core Audio stream inventory:",
            device.coreAudioInventoryMessage,
            device.usbCheckMessage,
            "",
            "OWNERSHIP PATH A — INTERFACE 6",
            device.interface6HandshakeMessage,
            "",
            "OWNERSHIP PATH B — COOPERATIVE ORDINARY OPEN",
            device.cooperativeInterfaceOpenMessage,
            "OWNERSHIP PATH C — NO-MATCH CONFIGURATION",
            device.noMatchHandoffMessage,
            "Delayed direct interface snapshot: \(device.directInterfaceSnapshotMessage)",
            "Post-handoff ordinary audio interface open/close: \(device.audioInterfaceOpenProbeMessage)",
            "",
            "NORMAL MATCHING RESTORE",
            device.normalMatchingRestoreMessage,
            "",
            "ORDINARY PARENT ACCESS",
            device.hostDeviceAccessMessage,
            "",
            "LINUX BOOT-STATUS COMPARATOR",
            device.linuxBootStatusMessage,
            "",
            "INTERFACE 6 PIPES",
            pipeLines.isEmpty ? "No pipe snapshot." : pipeLines.joined(separator: "\n"),
            "",
            "FIRMWARE",
            "Stock 1.43: static analysis pending",
            "Custom firmware: fallback research only",
            "DriverKit: last resort only",
            "",
            "END OF REPORT"
        ].joined(separator: "\n")

        let pasteboard = NSPasteboard.general
        pasteboard.clearContents()
        pasteboard.setString(report, forType: .string)
    }

    // MARK: - Reusable Components

    private var panelBackground: Color {
        Color.primary.opacity(0.035)
    }

    private var connectionColor: Color {
        switch device.connectionState {
        case .detected: return .green
        case .notDetected: return .secondary
        case .unavailable: return .orange
        }
    }

    private var usbColor: Color {
        switch device.usbState {
        case .interfaceInitialised, .communicating: return .green
        case .notCommunicating: return .orange
        case .unknown: return .secondary
        }
    }

    private func pageHeading(_ title: String, subtitle: String) -> some View {
        VStack(alignment: .leading, spacing: 5) {
            Text(title).font(.largeTitle.weight(.semibold))
            Text(subtitle).font(.callout).foregroundStyle(.secondary)
        }
        .padding(.bottom, 2)
    }

    private func sectionHeading(_ title: String, subtitle: String) -> some View {
        VStack(alignment: .leading, spacing: 4) {
            Text(title).font(.headline)
            Text(subtitle).font(.caption).foregroundStyle(.secondary)
        }
    }

    private func statusCard(
        title: String,
        value: String,
        detail: String,
        color: Color
    ) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            Text(title).font(.caption).foregroundStyle(.secondary)
            Text(value)
                .font(.subheadline.weight(.semibold))
                .foregroundStyle(color)
            Text(detail)
                .font(.caption2)
                .foregroundStyle(.secondary)
                .fixedSize(horizontal: false, vertical: true)
        }
        .frame(maxWidth: .infinity, minHeight: 105, alignment: .topLeading)
        .padding(14)
        .background(panelBackground, in: RoundedRectangle(cornerRadius: 10))
    }

    private func statusLine(_ title: String, _ value: String, color: Color) -> some View {
        HStack(spacing: 6) {
            Circle().fill(color).frame(width: 7, height: 7)
            Text(title).foregroundStyle(.secondary)
            Text(value).fontWeight(.medium)
        }
        .font(.caption)
    }

    private func targetPill(_ title: String) -> some View {
        Text(title)
            .font(.caption.weight(.medium))
            .padding(.horizontal, 10)
            .padding(.vertical, 6)
            .background(Color.primary.opacity(0.06), in: Capsule())
    }

    private func channelCard(
        title: String,
        count: String,
        rows: [(String, String)]
    ) -> some View {
        VStack(alignment: .leading, spacing: 12) {
            HStack(alignment: .firstTextBaseline) {
                Text(title).font(.headline)
                Spacer()
                Text(count)
                    .font(.title.weight(.semibold).monospacedDigit())
            }
            ForEach(rows.indices, id: \.self) { index in
                let row = rows[index]
                HStack(alignment: .top) {
                    if !row.0.isEmpty {
                        Text(row.0)
                            .font(.system(.caption, design: .monospaced).weight(.semibold))
                            .frame(width: 38, alignment: .leading)
                    }
                    Text(row.1)
                        .font(.callout)
                        .foregroundStyle(.secondary)
                    Spacer(minLength: 0)
                }
            }
        }
        .frame(maxWidth: .infinity, minHeight: 135, alignment: .topLeading)
        .padding(18)
        .background(panelBackground, in: RoundedRectangle(cornerRadius: 12))
    }

    private func capabilityRow(_ title: String, _ value: String) -> some View {
        HStack(alignment: .firstTextBaseline) {
            Text(title).foregroundStyle(.secondary)
            Spacer()
            Text(value).font(.system(.callout, design: .rounded).weight(.medium))
                .multilineTextAlignment(.trailing)
        }
    }

    private func diagnosticAction(
        title: String,
        detail: String,
        buttonTitle: String,
        disabled: Bool,
        action: @escaping () -> Void
    ) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            Text(title).font(.subheadline.weight(.semibold))
            Text(detail)
                .font(.caption)
                .foregroundStyle(.secondary)
                .textSelection(.enabled)
                .fixedSize(horizontal: false, vertical: true)
            Button(buttonTitle, action: action)
                .buttonStyle(.bordered)
                .disabled(disabled)
        }
    }
}
