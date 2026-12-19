import Foundation

@main
struct Mbox2AudioStreamTopologyTests {

    static func main() {
        let assignments = Mbox2AudioStreamTopology.assignments

        precondition(
            assignments.count == 4,
            "Expected exactly four streaming interface assignments."
        )

        precondition(
            assignments.map(\.interfaceNumber) == [2, 3, 4, 5],
            "Expected streaming interfaces 2, 3, 4 and 5."
        )

        precondition(
            Mbox2AudioStreamTopology.interfaces(for: .stream0) == [2, 3],
            "Logical stream 0 must contain interfaces 2 and 3."
        )

        precondition(
            Mbox2AudioStreamTopology.interfaces(for: .stream1) == [4, 5],
            "Logical stream 1 must contain interfaces 4 and 5."
        )

        for number: UInt8 in [2, 3] {
            precondition(
                Mbox2AudioStreamTopology
                    .assignment(forInterfaceNumber: number)?
                    .direction == .playback,
                "Interface \(number) must be playback/output."
            )
        }

        for number: UInt8 in [4, 5] {
            precondition(
                Mbox2AudioStreamTopology
                    .assignment(forInterfaceNumber: number)?
                    .direction == .capture,
                "Interface \(number) must be capture/input."
            )
        }

        precondition(
            Mbox2AudioStreamTopology.assignment(forInterfaceNumber: 6) == nil,
            "Interface 6 must not be classified as an audio stream interface."
        )

        precondition(
            Mbox2AudioStreamTopology.capturePairs.count == 2,
            "Expected two stereo capture pairs."
        )

        let analog = Mbox2AudioStreamTopology.capturePair(forInterfaceNumber: 4)
        precondition(
            analog?.firstChannelNumber == 1 &&
            analog?.channelCount == 2 &&
            analog?.source == .analog,
            "Interface 4 must map to analogue inputs 1-2."
        )

        let spdif = Mbox2AudioStreamTopology.capturePair(forInterfaceNumber: 5)
        precondition(
            spdif?.firstChannelNumber == 3 &&
            spdif?.channelCount == 2 &&
            spdif?.source == .spdif,
            "Interface 5 must map to S/PDIF inputs 3-4."
        )

        print("PASS: Four streaming interfaces are represented.")
        print("PASS: Interfaces 2 and 3 map to logical stream 0.")
        print("PASS: Interfaces 4 and 5 map to logical stream 1.")
        print("PASS: Interfaces 2 and 3 are playback/output.")
        print("PASS: Interfaces 4 and 5 are capture/input.")
        print("PASS: Interface 6 is excluded from the audio topology.")
        print("PASS: Interface 4 maps to analogue inputs 1-2.")
        print("PASS: Interface 5 maps to S/PDIF inputs 3-4.")
        print("ALL STREAM TOPOLOGY TESTS PASSED")
    }
}
