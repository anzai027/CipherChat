import Foundation
import Observation

@MainActor @Observable
final class ThreadItem: Identifiable {
    nonisolated let id: String
    fileprivate(set) var row: Fields

    init(_ value: Fields) {
        id = value.str("key")
        row = value
    }

    var room: Bool { id.hasPrefix("g/") }
    var peer: String { String(id.dropFirst(2)) }
    var name: String {
        let name = row.str("name")
        return name.isEmpty ? (room ? "群聊" : row.str("username")) : name
    }
    var badge: Int { row.flag("muted") ? 0 : min(Int(Int32.max), max(0, row.int("unread"))) }
}

@MainActor @Observable
final class Threads {
    private(set) var rows = [ThreadItem]()
    private(set) var unread = 0
    @ObservationIgnored private var lookup = [String: ThreadItem]()

    func replace(_ list: [Fields]) -> Bool {
        let order = list.map { $0.str("key") }
        return apply(list, order: order, reset: true)
    }

    func update(_ patch: Fields) -> Bool {
        guard let values = patch["items"] as? [Fields] else { return false }
        let order = patch["order"] as? [String]
        guard patch["order"] == nil || order != nil else { return false }
        return apply(values, order: order, reset: false)
    }

    private func apply(_ list: [Fields], order: [String]?, reset: Bool) -> Bool {
        var changes = [String: Fields]()
        for row in list {
            let id = row.str("key")
            guard (id.hasPrefix("p/") || id.hasPrefix("g/")), (3...128).contains(id.utf8.count),
                  changes[id] == nil else { return false }
            changes[id] = row
        }
        var count = unread
        if let order {
            // 先检查整个顺序，防止有缺项的更新只改到一半。
            let keys = Set(order)
            guard keys.count == order.count, changes.keys.allSatisfy(keys.contains),
                  order.allSatisfy({ changes[$0] != nil || (!reset && lookup[$0] != nil) })
            else { return false }
            var index = [String: ThreadItem]()
            var latest = [ThreadItem]()
            latest.reserveCapacity(order.count)
            index.reserveCapacity(order.count)
            count = 0
            for id in order {
                let item: ThreadItem
                if !reset, let prior = lookup[id] {
                    item = prior
                    if let fields = changes[id] { item.row = fields }
                } else if let fields = changes[id] {
                    item = ThreadItem(fields)
                } else { return false }
                latest.append(item)
                index[id] = item
                count += item.badge
            }
            lookup = index
            rows = latest
        } else {
            guard changes.keys.allSatisfy({ lookup[$0] != nil }) else { return false }
            // 只变回执或静音时不替换数组，也不遍历其他会话。
            for (id, fields) in changes {
                guard let item = lookup[id] else { return false }
                count -= item.badge
                item.row = fields
                count += item.badge
            }
        }
        if unread != count { unread = count }
        return true
    }
}
