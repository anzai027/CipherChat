import Foundation
import Observation

@MainActor @Observable
final class Draft {
    var text = "" {
        didSet { if oldValue != text { revision &+= 1 } }
    }
    @ObservationIgnored fileprivate var revision = 0
    fileprivate(set) var waiting = false
    fileprivate(set) var sent = 0
}

@MainActor
final class Outbox {
    private var pending = [String: (key: String, draft: Draft, revision: Int)]()

    func begin(_ draft: Draft, key: String) -> String? {
        guard !key.isEmpty, !draft.waiting else { return nil }
        let id = UUID().uuidString
        draft.waiting = true
        pending[id] = (key, draft, draft.revision)
        return id
    }

    func finish(_ id: String, key: String, accepted: Bool) {
        guard let item = pending[id], item.key == key else { return }
        pending.removeValue(forKey: id)
        item.draft.waiting = false
        guard accepted else { return }
        // 等待期间即使重新输入了相同内容，也要保留新的草稿。
        if item.draft.revision == item.revision { item.draft.text = "" }
        item.draft.sent &+= 1
    }

    func clear() {
        for item in pending.values { item.draft.waiting = false }
        pending.removeAll()
    }
}
