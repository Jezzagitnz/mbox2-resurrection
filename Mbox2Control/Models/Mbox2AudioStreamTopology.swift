import Foundation

enum Mbox2LogicalStream: Int, CaseIterable {
    case stream0 = 0
    case stream1 = 1
}

enum Mbox2AudioStreamDirection: Equatable {
    case unresolved
    case playback
    case capture
}

struct Mbox2AudioInterfaceAssignment: Equatable {
    let interfaceNumber: UInt8
    let logicalStream: Mbox2LogicalStream
    let direction: Mbox2AudioStreamDirection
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

enum Mbox2AudioStreamTopology {

    static let assignments: [Mbox2AudioInterfaceAssignment] = [
        Mbox2AudioInterfaceAssignment(
            interfaceNumber: 2,
            logicalStream: .stream0,
            direction: .playback
        ),
        Mbox2AudioInterfaceAssignment(
            interfaceNumber: 3,
            logicalStream: .stream0,
            direction: .playback
        ),
        Mbox2AudioInterfaceAssignment(
            interfaceNumber: 4,
            logicalStream: .stream1,
            direction: .capture
        ),
        Mbox2AudioInterfaceAssignment(
            interfaceNumber: 5,
            logicalStream: .stream1,
            direction: .capture
        )
    ]

    // Original engine order plus the Mbox 2 default I/O map:
    // interface 4 supplies analogue inputs 1-2; interface 5 supplies S/PDIF 3-4.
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

    static func capturePair(
        forInterfaceNumber number: UInt8
    ) -> Mbox2CapturePairAssignment? {
        capturePairs.first { $0.interfaceNumber == number }
    }

    static func assignment(
        forInterfaceNumber number: UInt8
    ) -> Mbox2AudioInterfaceAssignment? {
        assignments.first {
            $0.interfaceNumber == number
        }
    }

    static func interfaces(
        for stream: Mbox2LogicalStream
    ) -> [UInt8] {
        assignments
            .filter { $0.logicalStream == stream }
            .map(\.interfaceNumber)
    }
}
