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
