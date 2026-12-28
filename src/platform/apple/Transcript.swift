import SwiftUI

struct Picture: Identifiable {
    let path: String
    let name: String
    let previous: Bool
    let next: Bool
    var id: String { path }
}

// 每次弹窗使用独立标识，保存前仍要核对原附件。
struct Export: Identifiable {
    let id = UUID()
    let source: String
    let name: String
    let bytes: Int?
    init(_ photo: Picture) {
        source = photo.id
        name = photo.name
        bytes = nil
    }
    init(_ line: Line) {
        source = line.id
        name = line.text
        bytes = line.bytes
    }
    func matches(_ photo: Picture) -> Bool {
        bytes == nil && source == photo.id && name == photo.name
    }
    func matches(_ line: Line) -> Bool {
        line.attachment && source == line.id && name == line.text && bytes == line.bytes
    }
}

enum Excerpt {
    static func text(_ body: String, term: String) -> AttributedString {
        guard !term.isEmpty, let match = body.range(of: term, options: .caseInsensitive) else {
            return AttributedString(String(body.prefix(140)))
        }
        // 让长消息里的命中词出现在前几行，同时保留整段原文供跳转。
        let start = body.index(match.lowerBound, offsetBy: -16, limitedBy: body.startIndex) ?? body.startIndex
        let end = body.index(match.upperBound, offsetBy: 90, limitedBy: body.endIndex) ?? body.endIndex
        let excerpt = String(body[start..<match.lowerBound]).replacingOccurrences(of: "\n", with: " ")
            .replacingOccurrences(of: "\r", with: " ")
        var result = AttributedString((start == body.startIndex ? "" : "…") + excerpt)
        var word = AttributedString(String(body[match]))
        word.backgroundColor = Color.yellow.opacity(0.35)
        word.font = Font.body.bold()
        result.append(word)
        result.append(AttributedString(String(body[match.upperBound..<end]) + (end == body.endIndex ? "" : "…")))
        return result
    }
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
    let aspect: CGFloat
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
    func belongs(to key: String) -> Bool {
        !key.isEmpty && !message.isEmpty && id == key + "/" + author + "/" + message
    }

    init(_ fields: Fields, revision: Int) {
        self.revision = revision
        id = fields.str("key")
        message = fields.str("id")
        author = fields.str("author")
        name = fields.str("sender")
        avatar = fields.str("avatar")
        text = fields.str("body")
        let stamp = fields.int("stamp")
        if stamp > 0 && stamp < 253_402_300_800_000 {
            let date = Date(timeIntervalSince1970: Double(stamp) / 1000)
            time = date.formatted(date: .omitted, time: .shortened)
        } else {
            let clock = fields.str("time").split(separator: " ").last ?? ""
            time = String(clock.prefix(5))
        }
        mark = fields.str("mark")
        status = fields.str("status")
        divider = fields.str("divider")
        reply = fields.str("reply")
        let quote = fields.row("citation")
        citation = reply.isEmpty ? "" : quote.isEmpty ? "引用的消息" : quote.str("name") + " · " + quote.str("text")
        source = fields.flag("fileVerified") || fields.flag("fileLocal") ? fields.str("fileSource") : ""
        attachment = fields.flag("file")
        media = fields.str("media")
        let width = fields.int("width"), height = fields.int("height")
        if !source.isEmpty, (1...248).contains(width), (1...156).contains(height) {
            aspect = CGFloat(width) / CGFloat(height)
        } else {
            aspect = 1
        }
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
    @ObservationIgnored private var identifiers = Set<String>()
    @ObservationIgnored private(set) var revised: Range<Int>?
    private(set) var revision = 0
    private(set) var waiting = false

    // 会话切换和完整刷新都必须带上可用的消息列表。
    func receive(_ packet: Fields, key: String, reset: Bool) -> Bool {
        if waiting && !reset { return false }
        if packet["patch"] == nil && key.isEmpty && reset {
            waiting = false
            return apply([:], key: "", reset: true)
        }
        if let patch = packet["patch"] as? Fields,
           patch["start"] is Int, patch["tail"] is Int, patch["items"] is [Fields],
           apply(patch, key: key, reset: reset) {
            if waiting { waiting = false }
            return true
        }
        // 不留下上一位联系人的消息，也不把后续增量当成完整记录。
        _ = apply([:], key: "", reset: true)
        waiting = true
        return false
    }

    // 打开确认框后，原消息可能已移除，或重发资格已改变。
    func allows(_ original: Line, key: String, resend: Bool) -> Bool {
        guard key == target, original.belongs(to: key),
              let line = rows.first(where: { $0.id == original.id }),
              line.text == original.text, line.own == original.own, line.attachment == original.attachment else {
            return false
        }
        if resend { return original.resend && line.resend && line.version == original.version }
        return !original.pending && !line.pending
    }

    func apply(_ patch: Fields, key: String, reset: Bool) -> Bool {
        let replace = reset || key != target
        let start = patch.int("start"), tail = patch.int("tail")
        let count = replace ? 0 : rows.count
        guard start >= 0, tail >= 0, start <= count, tail <= count - start else { return false }
        let fresh = patch.rows("items").map { Line($0, revision: revision &+ 1) }
        guard fresh.allSatisfy({ $0.belongs(to: key) }) else { return false }
        let range = start..<(count - tail)
        // 只变回执时，旧行标识已通过校验。
        if !replace && range.count == fresh.count &&
            zip(rows[range], fresh).allSatisfy({ $0.0.id == $0.1.id }) {
            revised = range
        } else {
            let added = Set(fresh.map(\.id))
            guard added.count == fresh.count else { return false }
            if replace {
                identifiers = added
            } else {
                let removed = Set(rows[range].map(\.id))
                guard added.allSatisfy({ !identifiers.contains($0) || removed.contains($0) }) else { return false }
                identifiers.subtract(removed)
                identifiers.formUnion(added)
            }
            revised = nil
        }
        if replace { rows = fresh }
        else { rows.replaceSubrange(range, with: fresh) }
        target = key
        revision &+= 1
        return true
    }
}
