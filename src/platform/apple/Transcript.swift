import SwiftUI

struct Picture: Identifiable {
    let path: String
    let name: String
    let previous: Bool
    let next: Bool
    var id: String { path }
}

struct Line: Identifiable {
    let id: String
    let message: String
    let author: String
    let name: String
    let avatar: String
    let text: String
    let time: String
    let mark: String
    let status: String
    let divider: String
    let reply: String
    let citation: String
    let source: String
    let attachment: Bool
    let media: String
    let bytes: Int
    let own: Bool
    let first: Bool
    let last: Bool
    let boundary: Bool
    let pending: Bool
    let retry: Bool
    let resend: Bool
    let version: Int
    let revision: Int
    var photo: Bool { attachment && ["image/jpeg", "image/png"].contains(media) }

    init(_ fields: Fields, revision: Int) {
        self.revision = revision
        id = fields.str("key")
        message = fields.str("id")
        author = fields.str("author")
        name = fields.str("sender")
        avatar = fields.str("avatar")
        text = fields.str("body")
        let clock = fields.str("time").split(separator: " ").last ?? ""
        time = String(clock.prefix(5))
        mark = fields.str("mark")
        status = fields.str("status")
        divider = fields.str("divider")
        reply = fields.str("reply")
        let quote = fields.row("citation")
        citation = reply.isEmpty ? "" : quote.isEmpty ? "引用的消息" : quote.str("name") + " · " + quote.str("text")
        source = fields.flag("fileVerified") || fields.flag("fileLocal") ? fields.str("fileSource") : ""
        attachment = fields.flag("file")
        media = fields.str("media")
        bytes = fields.int("bytes")
        own = fields.flag("mine")
        first = !fields.flag("joinedAbove")
        last = !fields.flag("joinedBelow")
        boundary = fields.flag("boundary")
        pending = fields.flag("pending")
        retry = fields.flag("retry")
        resend = fields.flag("resend")
        version = fields.int("version")
    }
}

@MainActor @Observable
final class Transcript {
    @ObservationIgnored private(set) var rows: [Line] = []
    @ObservationIgnored private var target = ""
    private(set) var revision = 0

    func apply(_ patch: Fields, key: String, reset: Bool) -> Bool {
        let replace = reset || key != target
        let start = patch.int("start"), tail = patch.int("tail")
        let count = replace ? 0 : rows.count
        guard start >= 0, tail >= 0, start <= count, tail <= count - start else { return false }
        let fresh = patch.rows("items").map { Line($0, revision: revision &+ 1) }
        // 不接受跨会话或重复标识，防止复用到错误的气泡。
        var ids = Set<String>()
        if !replace {
            for row in rows.prefix(start) { ids.insert(row.id) }
            for row in rows.suffix(tail) { ids.insert(row.id) }
        }
        for line in fresh {
            guard !line.message.isEmpty, line.id.hasPrefix(key + "/"), ids.insert(line.id).inserted else { return false }
        }
        if replace { rows = fresh }
        else { rows.replaceSubrange(start..<(count - tail), with: fresh) }
        target = key
        revision &+= 1
        return true
    }
}
