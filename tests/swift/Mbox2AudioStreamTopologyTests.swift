import Foundation

@main
struct Mbox2AudioStreamTopologyTests {

    static func main() {
        let allAssignments = Mbox2AudioStreamTopology.assignments
        let defaultAssignments = Mbox2AudioStreamTopology.defaultAssignments

        precondition(
            allAssignments.map(\.interfaceNumber) == [2, 3, 4, 5],
            "The original stream table must retain interfaces 2, 3, 4 and 5."
        )
        precondition(
            defaultAssignments.map(\.interfaceNumber) == [2, 4, 5],
            "The default Internal-clock profile must enable only interfaces 2, 4 and 5."
        )
        precondition(
            Mbox2AudioStreamTopology.defaultConfigurationInterfaceMask == 0x34,
            "The default interface mask must match the original driver."
        )
        precondition(
            Mbox2AudioStreamTopology.interfaces(for: .playback) == [2],
            "Default playback must use interface 2 only."
        )
        precondition(
            Mbox2AudioStreamTopology.interfaces(for: .capture) == [4, 5],
            "Default capture must use interfaces 4 and 5."
        )

        let playback = Mbox2AudioStreamTopology.assignment(forInterfaceNumber: 2)
        precondition(
            playback?.direction == .playback &&
            playback?.defaultAlternateSetting == 3 &&
            playback?.transferImplementation == .asynchronousWrite,
            "Interface 2 must be default alt-3 asynchronous playback."
        )

        let alternateOutput = Mbox2AudioStreamTopology.assignment(forInterfaceNumber: 3)
        precondition(
            alternateOutput?.direction == .playback &&
            alternateOutput?.defaultAlternateSetting == nil &&
            alternateOutput?.transferImplementation == nil,
            "Interface 3 must remain known but disabled in the default profile."
        )

        for number: UInt8 in [4, 5] {
            let assignment = Mbox2AudioStreamTopology.assignment(forInterfaceNumber: number)
            precondition(
                assignment?.direction == .capture &&
                assignment?.defaultAlternateSetting == 3 &&
                assignment?.transferImplementation == .adaptiveRead,
                "Interfaces 4 and 5 must be default alt-3 adaptive capture."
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

        let endpoints = Mbox2AudioStreamTopology.defaultAlt3Endpoints
        precondition(
            endpoints.map(\.address) == [0x03, 0x83, 0x85, 0x86],
            "Default alt-3 endpoint addresses must match the descriptor audit."
        )
        precondition(
            Mbox2AudioStreamTopology.defaultDataEndpointAddresses == [0x03, 0x85, 0x86],
            "The feedback endpoint must not be treated as an audio data endpoint."
        )
        precondition(
            Mbox2AudioStreamTopology.endpoint(forAddress: 0x83)?.isFeedbackEndpoint == true,
            "Endpoint 0x83 must be classified as explicit feedback."
        )
        precondition(
            Mbox2AudioStreamTopology.endpoint(forAddress: 0x03)?.direction == .output,
            "Playback endpoint 0x03 must be OUT."
        )
        precondition(
            Mbox2AudioStreamTopology.endpoint(forAddress: 0x85)?.direction == .input &&
            Mbox2AudioStreamTopology.endpoint(forAddress: 0x86)?.direction == .input,
            "Capture endpoints 0x85 and 0x86 must be IN."
        )

        let format = Mbox2AudioStreamTopology.defaultWireFormat
        precondition(
            format.bitDepth == 24 &&
            format.bytesPerSample == 3 &&
            format.isSigned &&
            format.isBigEndian,
            "Default wire PCM must be packed signed 24-bit big-endian."
        )
        precondition(
            Mbox2AudioStreamTopology.defaultSampleRate == 48_000 &&
            Mbox2AudioStreamTopology.evidencedSampleRates == [44_100, 48_000],
            "Only the two rates evidenced in the original driver may be represented."
        )

        print("PASS: Original stream table retains interfaces 2, 3, 4 and 5.")
        print("PASS: Default profile enables interfaces 2, 4 and 5 only.")
        print("PASS: Default playback uses interface 2 at alternate 3.")
        print("PASS: Interface 3 remains disabled in the default profile.")
        print("PASS: Interfaces 4 and 5 provide the two capture pairs.")
        print("PASS: Interface 6 is excluded from the audio topology.")
        print("PASS: Endpoints 0x03, 0x85 and 0x86 carry audio data.")
        print("PASS: Endpoint 0x83 is separate explicit feedback.")
        print("PASS: Default wire format is packed signed 24-bit big-endian.")
        print("PASS: 48 kHz is the default; 44.1 kHz remains evidenced.")
        print("ALL STREAM TOPOLOGY TESTS PASSED")
    }
}
