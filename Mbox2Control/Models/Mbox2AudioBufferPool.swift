import Foundation

enum Mbox2AudioBufferOwnership: Equatable {
    case available
    case beingWritten
    case readyForConsumer
    case beingRead
}

struct Mbox2AudioBufferSlot: Equatable {
    let id: Int
    fileprivate(set) var ownership: Mbox2AudioBufferOwnership = .available
}

struct Mbox2AudioBufferPool {

    let direction: Mbox2AudioStreamDirection

    private(set) var slots: [Mbox2AudioBufferSlot]

    init(
        direction: Mbox2AudioStreamDirection,
        bufferCount: Int
    ) {
        precondition(bufferCount > 0, "Buffer count must be positive.")

        self.direction = direction
        self.slots = (0..<bufferCount).map {
            Mbox2AudioBufferSlot(id: $0)
        }
    }

    func ownership(
        ofBuffer id: Int
    ) -> Mbox2AudioBufferOwnership? {
        slots.first { $0.id == id }?.ownership
    }

    private func slotIndex(for id: Int) -> Int? {
        slots.firstIndex { $0.id == id }
    }

    mutating func beginWrite(bufferID: Int) -> Bool {
        guard let index = slotIndex(for: bufferID),
              slots[index].ownership == .available else {
            return false
        }

        slots[index].ownership = .beingWritten
        return true
    }

    mutating func publish(bufferID: Int) -> Bool {
        guard let index = slotIndex(for: bufferID),
              slots[index].ownership == .beingWritten else {
            return false
        }

        slots[index].ownership = .readyForConsumer
        return true
    }

    mutating func beginRead(bufferID: Int) -> Bool {
        guard let index = slotIndex(for: bufferID),
              slots[index].ownership == .readyForConsumer else {
            return false
        }

        slots[index].ownership = .beingRead
        return true
    }

    mutating func finishRead(bufferID: Int) -> Bool {
        guard let index = slotIndex(for: bufferID),
              slots[index].ownership == .beingRead else {
            return false
        }

        slots[index].ownership = .available
        return true
    }

    var availableBufferIDs: [Int] {
        slots
            .filter { $0.ownership == .available }
            .map(\.id)
    }

    var readyBufferIDs: [Int] {
        slots
            .filter { $0.ownership == .readyForConsumer }
            .map(\.id)
    }
}
