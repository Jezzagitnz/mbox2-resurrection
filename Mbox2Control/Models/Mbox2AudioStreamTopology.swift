import Foundation

enum Mbox2LogicalStream: Int, CaseIterable {
    case stream0 = 0
    case stream1 = 1

    static let playback = stream0
    static let capture = stream1
}

enum Mbox2AudioStreamDirection: Equatable {
    case unresolved
    case playback
    case capture
}

enum Mbox2TransferImplementation: Equatable {
    case asynchronousWrite
    case adaptiveRead
}

struct Mbox2AudioInterfaceAssignment: Equatable {
    let interfaceNumber: UInt8
    let logicalStream: Mbox2LogicalStream
    let direction: Mbox2AudioStreamDirection
    let defaultAlternateSetting: UInt8?
    let transferImplementation: Mbox2TransferImplementation?
    
    var isEnabledInDefaultProfile: Bool {
        defaultAlternateSetting != nil
    }
}

enum Mbox2CapturePairSource: Equatable {
    case analog
    case spdif
}

struct Mbox2CapturePairAssignment: Equatable {
    let interfaceNumber: UInt8
    let firstChannelNumber: UInt8
    let channelCount: UInt8
    let source: Mbox2CapturePairSource
}

enum Mbox2USBEndpointDirection: Equatable {
    case input
    case output
}

struct Mbox2AudioEndpointAssignment: Equatable {
    let interfaceNumber: UInt8
    let alternateSetting: UInt8
    let address: UInt8
    let direction: Mbox2USBEndpointDirection
    let maximumPacketBytes: UInt16
    let isFeedbackEndpoint: Bool
}

struct Mbox2WireAudioFormat: Equatable {
    let bitDepth: UInt8
    let bytesPerSample: UInt8
    let isSigned: Bool
    let isBigEndian: Bool
}

enum Mbox2AudioStreamTopology {
    // The original driver's kStreamInterface table contains four stream
    // interfaces. Interface 3 is a real alternate output path, but it is
    // disabled in the default Internal-clock profile (mask 0x34).
    static let assignments: [Mbox2AudioInterfaceAssignment] = [
        Mbox2AudioInterfaceAssignment(
            interfaceNumber: 2,
            logicalStream: .playback,
            direction: .playback,
            defaultAlternateSetting: 3,
            transferImplementation: .asynchronousWrite
        ),
        Mbox2AudioInterfaceAssignment(
            interfaceNumber: 3,
            logicalStream: .playback,
            direction: .playback,
            defaultAlternateSetting: nil,
            transferImplementation: nil
        ),
        Mbox2AudioInterfaceAssignment(
            interfaceNumber: 4,
            logicalStream: .capture,
            direction: .capture,
            defaultAlternateSetting: 3,
            transferImplementation: .adaptiveRead
        ),
        Mbox2AudioInterfaceAssignment(
            interfaceNumber: 5,
            logicalStream: .capture,
            direction: .capture,
            defaultAlternateSetting: 3,
            transferImplementation: .adaptiveRead
        )
    ]

    static let defaultConfigurationInterfaceMask: UInt8 = 0x34
    static let defaultSampleRate: UInt32 = 48_000
    static let evidencedSampleRates: [UInt32] = [44_100, 48_000]

    static let defaultWireFormat = Mbox2WireAudioFormat(
        bitDepth: 24,
        bytesPerSample: 3,
        isSigned: true,
        isBigEndian: true
    )

    // Interface 2 carries stereo playback data on 0x03 OUT. Its linked
    // explicit-feedback endpoint is 0x83 IN; that endpoint is not audio.
    // Interfaces 4 and 5 each carry one stereo capture pair.
    static let defaultAlt3Endpoints: [Mbox2AudioEndpointAssignment] = [
        Mbox2AudioEndpointAssignment(
            interfaceNumber: 2,
            alternateSetting: 3,
            address: 0x03,
            direction: .output,
            maximumPacketBytes: 296,
            isFeedbackEndpoint: false
        ),
        Mbox2AudioEndpointAssignment(
            interfaceNumber: 2,
            alternateSetting: 3,
            address: 0x83,
            direction: .input,
            maximumPacketBytes: 3,
            isFeedbackEndpoint: true
        ),
        Mbox2AudioEndpointAssignment(
            interfaceNumber: 4,
            alternateSetting: 3,
            address: 0x85,
            direction: .input,
            maximumPacketBytes: 296,
            isFeedbackEndpoint: false
        ),
        Mbox2AudioEndpointAssignment(
            interfaceNumber: 5,
            alternateSetting: 3,
            address: 0x86,
            direction: .input,
            maximumPacketBytes: 296,
            isFeedbackEndpoint: false
        )
    ]

    static let defaultDataEndpointAddresses: [UInt8] = [0x03, 0x85, 0x86]
    static let defaultFeedbackEndpointAddress: UInt8 = 0x83

    // The original engine appends interface 4 before interface 5. The Mbox 2
    // channel map labels these analogue inputs 1-2 and S/PDIF inputs 3-4.
    static let capturePairs: [Mbox2CapturePairAssignment] = [
        Mbox2CapturePairAssignment(
            interfaceNumber: 4,
            firstChannelNumber: 1,
            channelCount: 2,
            source: .analog
        ),
        Mbox2CapturePairAssignment(
            interfaceNumber: 5,
            firstChannelNumber: 3,
            channelCount: 2,
            source: .spdif
        )
    ]

    static var defaultAssignments: [Mbox2AudioInterfaceAssignment] {
        assignments.filter(\.isEnabledInDefaultProfile)
    }

    static func capturePair(
        forInterfaceNumber number: UInt8
    ) -> Mbox2CapturePairAssignment? {
        capturePairs.first { $0.interfaceNumber == number }
    }

    static func assignment(
        forInterfaceNumber number: UInt8
    ) -> Mbox2AudioInterfaceAssignment? {
        assignments.first { $0.interfaceNumber == number }
    }

    static func interfaces(
        for stream: Mbox2LogicalStream
    ) -> [UInt8] {
        defaultAssignments
            .filter { $0.logicalStream == stream }
            .map(\.interfaceNumber)
    }

    static func endpoint(
        forAddress address: UInt8
    ) -> Mbox2AudioEndpointAssignment? {
        defaultAlt3Endpoints.first { $0.address == address }
    }
}
