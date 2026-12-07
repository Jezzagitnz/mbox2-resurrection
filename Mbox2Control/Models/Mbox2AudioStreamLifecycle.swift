import Foundation

enum Mbox2AudioStreamState: Equatable {
    case stopped
    case starting
    case running
    case stopping
    case error
}

struct Mbox2AudioStreamLifecycle {

    let stream: Mbox2LogicalStream

    private(set) var state: Mbox2AudioStreamState = .stopped

    mutating func transition(
        to nextState: Mbox2AudioStreamState
    ) -> Bool {

        let allowed: Bool

        switch (state, nextState) {
        case (.stopped, .starting),
             (.starting, .running),
             (.starting, .stopping),
             (.starting, .error),
             (.running, .stopping),
             (.running, .error),
             (.stopping, .stopped),
             (.stopping, .error),
             (.error, .stopped):
            allowed = true

        default:
            allowed = false
        }

        guard allowed else {
            return false
        }

        state = nextState
        return true
    }
}

enum Mbox2AudioBufferRoute: Equatable {
    case playbackToDevice
    case captureFromDevice
}

enum Mbox2AudioBufferRouting {

    static func route(
        for direction: Mbox2AudioStreamDirection
    ) -> Mbox2AudioBufferRoute? {

        switch direction {
        case .playback:
            return .playbackToDevice

        case .capture:
            return .captureFromDevice

        case .unresolved:
            return nil
        }
    }
}
