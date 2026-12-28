import XCTest

final class Turn: XCTestCase {
    @MainActor
    func testLandscape() throws {
        let app = XCUIApplication(bundleIdentifier: "org.cipherchat.mobile")
        guard app.state != .notRunning else {
            XCTFail("CipherChat must already be running")
            return
        }
        app.activate()
        XCTAssertTrue(app.wait(for: .runningForeground, timeout: 30))
        XCUIDevice.shared.orientation = .landscapeRight
        // 等待主机核对窗口尺寸、截取两种布局并结束测试应用。
        XCTAssertTrue(app.wait(for: .notRunning, timeout: 120))
    }
}

import SwiftUI
import UIKit

final class TranscriptTests: XCTestCase {
    private func item(_ number: Int, key: String = "p/alice", mark: String = "saved") -> Fields {
        ["id": String(number), "key": key + "/alice/" + String(number), "author": "alice",
         "body": "周六见 👩🏽‍💻\nSee you then.", "mark": mark, "time": "12-27 12:31"]
    }

    func testGroupContext() {
        let initial = GroupTarget(session: 1, key: "g/lake", version: "4")
        XCTAssertTrue(initial.matches(initial))
        XCTAssertFalse(initial.matches(GroupTarget(session: 2, key: "g/lake", version: "4")))
        XCTAssertFalse(initial.matches(GroupTarget(session: 1, key: "g/path", version: "4")))
        XCTAssertFalse(initial.matches(GroupTarget(session: 1, key: "g/lake", version: "5")))
        let unknown = GroupTarget(session: 1, key: "g/lake", version: "")
        let direct = GroupTarget(session: 1, key: "p/lake", version: "4")
        XCTAssertFalse(unknown.matches(unknown))
        XCTAssertFalse(direct.matches(direct))
    }

    func testUsername() {
        XCTAssertEqual(Username.normalized("  @KeViN\n"), "kevin")
        XCTAssertEqual(Username.normalized("A_2"), "a_2")
        let last = String(repeating: "W", count: 24)
        XCTAssertEqual(Username.normalized(last), last.lowercased())
        for text in ["", "@", "@Ab", "@@Kevin", "@ KeVin", "ro bin", "a-b", "小明1",
                     "Kevin", "a\u{301}bc", "user@home", last + "0"] {
            XCTAssertNil(Username.normalized(text))
        }
        for nick in ["林夏7", " Zoë_3 ", "A-Ⅵ", String(repeating: "山", count: 24)] {
            XCTAssertTrue(Nickname.issue(nick).isEmpty)
        }
        for nick in ["", "  ", "林 夏", "A🛶", "a\u{301}", "a\tb", "A+B", String(repeating: "山", count: 25)] {
            XCTAssertFalse(Nickname.issue(nick).isEmpty)
        }
        XCTAssertFalse(Password.same("Case", "case"))
    }

    func testSystemClock() {
        var row = item(1)
        XCTAssertEqual(Line(row, revision: 1).time, "12:31")
        for stamp in [1_798_416_060_000, 1_798_459_260_000] {
            row["stamp"] = stamp
            let date = Date(timeIntervalSince1970: Double(stamp) / 1000)
            XCTAssertEqual(Line(row, revision: 2).time, date.formatted(date: .omitted, time: .shortened))
        }
        row["stamp"] = Int.max
        XCTAssertEqual(Line(row, revision: 3).time, "12:31")
    }

    func testPasswordEntry() {
        let first = "a\u{0301}", second = "\u{e1}"
        XCTAssertEqual(first, second)
        XCTAssertFalse(Password.same(first, second))
        XCTAssertTrue(Password.same(first, first))
        XCTAssertFalse(Password.fits(String(repeating: "x", count: 11)))
        XCTAssertTrue(Password.fits(String(repeating: "界", count: 4)))
        XCTAssertTrue(Password.fits(String(repeating: "🌱", count: 64)))
        XCTAssertFalse(Password.fits(String(repeating: "🌱", count: 64) + "x"))
        XCTAssertFalse(Password.lock(String(repeating: "界", count: 7)))
        XCTAssertTrue(Password.lock(String(repeating: "界", count: 8)))
        XCTAssertTrue(Password.lock(String(repeating: "🌱", count: 64)))
        XCTAssertFalse(Password.lock(String(repeating: "🌱", count: 64) + "x"))
    }

    @MainActor
    func testDraftAcknowledgements() throws {
        let box = Outbox()
        let first = Draft(), second = Draft()
        first.text = "在输入中"
        second.text = "一段新消息"
        let a = try XCTUnwrap(box.begin(first, key: "g/garden"))
        let b = try XCTUnwrap(box.begin(second, key: "p/leaf"))
        XCTAssertNil(box.begin(first, key: "g/garden"))
        box.finish(a, key: "p/leaf", accepted: true)
        XCTAssertTrue(first.waiting)
        box.finish(b, key: "p/leaf", accepted: false)
        box.finish(a, key: "g/garden", accepted: true)
        XCTAssertTrue(first.text.isEmpty)
        XCTAssertEqual(first.sent, 1)
        XCTAssertEqual(second.text, "一段新消息")
        XCTAssertEqual(second.sent, 0)
        XCTAssertFalse(first.waiting || second.waiting)
        let c = try XCTUnwrap(box.begin(second, key: "p/leaf"))
        second.text = ""
        second.text = "一段新消息"
        box.finish(c, key: "p/leaf", accepted: true)
        XCTAssertEqual(second.text, "一段新消息")
        XCTAssertEqual(second.sent, 1)
        let d = try XCTUnwrap(box.begin(second, key: "p/leaf"))
        box.clear()
        box.finish(d, key: "p/leaf", accepted: true)
        XCTAssertFalse(second.waiting)
        XCTAssertEqual(second.sent, 1)
        XCTAssertEqual(second.text, "一段新消息")
        first.text = String(repeating: "🌱", count: 2048)
        XCTAssertEqual(first.excess, 0)
        let exact = try XCTUnwrap(box.begin(first, key: "p/lake"))
        box.finish(exact, key: "p/lake", accepted: false)
        first.text += "界"
        XCTAssertEqual(first.excess, 3)
        XCTAssertNil(box.begin(first, key: "p/lake"))
        XCTAssertFalse(first.waiting)
        first.text = "a\u{301}"
        let changed = try XCTUnwrap(box.begin(first, key: "p/lake"))
        first.text = "\u{e1}"
        box.finish(changed, key: "p/lake", accepted: true)
        XCTAssertTrue(first.text.utf8.elementsEqual("\u{e1}".utf8))
    }

    @MainActor
    func testConfirmedMessage() throws {
        let feed = Transcript()
        let key = "p/alice"
        var row = item(1)
        row["resend"] = true
        row["version"] = 4
        row["mine"] = true
        XCTAssertTrue(feed.apply(["items": [row]], key: key, reset: true))
        let original = try XCTUnwrap(feed.rows.first)
        XCTAssertTrue(feed.allows(original, key: key, resend: true))
        XCTAssertTrue(feed.allows(original, key: key, resend: false))
        XCTAssertFalse(feed.allows(original, key: "g/alice", resend: false))
        var bad = row
        bad["author"] = "bob"
        XCTAssertFalse(feed.apply(["items": [bad]], key: key, reset: false))
        bad = row
        bad["id"] = "2"
        XCTAssertFalse(feed.apply(["items": [bad]], key: key, reset: true))
        row["version"] = 5
        XCTAssertTrue(feed.apply(["items": [row]], key: key, reset: false))
        XCTAssertFalse(feed.allows(original, key: key, resend: true))
        row["pending"] = true
        row["resend"] = false
        XCTAssertTrue(feed.apply(["items": [row]], key: key, reset: false))
        XCTAssertFalse(feed.allows(original, key: key, resend: false))
        XCTAssertTrue(feed.apply([:], key: key, reset: false))
        XCTAssertFalse(feed.allows(original, key: key, resend: false))
        XCTAssertTrue(feed.apply(["items": [item(1, key: "g/alice")]], key: "g/alice", reset: true))
        XCTAssertFalse(feed.allows(original, key: "g/alice", resend: false))
    }

    @MainActor
    func testMissingChannelHistory() throws {
        let feed = Transcript()
        func packet(_ rows: [Fields]) -> Fields {
            ["patch": ["start": 0, "tail": 0, "items": rows] as Fields]
        }
        let alice = packet([item(1)])
        let group = packet([item(2, key: "g/hill")])
        XCTAssertTrue(feed.receive(alice, key: "p/alice", reset: true))
        let old = try XCTUnwrap(feed.rows.first)
        XCTAssertFalse(feed.receive([:], key: "g/hill", reset: false))
        XCTAssertTrue(feed.waiting && feed.rows.isEmpty)
        XCTAssertFalse(feed.allows(old, key: "p/alice", resend: false))
        XCTAssertFalse(feed.receive(group, key: "g/hill", reset: false))
        XCTAssertTrue(feed.waiting && feed.rows.isEmpty)
        XCTAssertFalse(feed.receive(alice, key: "g/hill", reset: true))
        XCTAssertTrue(feed.waiting && feed.rows.isEmpty)
        XCTAssertTrue(feed.receive(group, key: "g/hill", reset: true))
        XCTAssertFalse(feed.waiting)
        XCTAssertEqual(feed.rows.map(\.message), ["2"])
        XCTAssertFalse(feed.receive(["patch": ["items": [item(3)]]], key: "p/alice", reset: false))
        XCTAssertTrue(feed.waiting && feed.rows.isEmpty)
        XCTAssertTrue(feed.receive([:], key: "", reset: true))
        XCTAssertFalse(feed.waiting)
        XCTAssertTrue(feed.receive(packet([]), key: "p/alice", reset: false))
        XCTAssertTrue(feed.rows.isEmpty)
    }

    @MainActor
    func testConversationBoundary() throws {
        let feed = Transcript()
        let a = item(1), b = item(2)
        XCTAssertTrue(feed.apply(["items": [a, b]], key: "p/alice", reset: true))
        let rev = feed.revision
        XCTAssertFalse(feed.apply(["start": 1, "tail": 1, "items": [a]], key: "p/alice", reset: false))
        XCTAssertFalse(feed.apply(["start": 3], key: "p/alice", reset: false))
        XCTAssertFalse(feed.apply(["items": [a]], key: "g/group", reset: false))
        XCTAssertEqual(feed.revision, rev)
        XCTAssertEqual(feed.rows.count, 2)
        XCTAssertTrue(feed.apply(["start": 1, "items": [item(2, mark: "read")]], key: "p/alice", reset: false))
        XCTAssertEqual(feed.rows.first?.revision, rev)
        XCTAssertEqual(feed.rows.last?.mark, "read")
        XCTAssertEqual(feed.revised, 1..<2)
        let valid = feed.revision
        XCTAssertFalse(feed.apply(["items": [a,a]], key: "p/alice", reset: true))
        XCTAssertFalse(feed.apply(["start": 1, "items": [a]], key: "p/alice", reset: false))
        XCTAssertEqual(feed.revision, valid)
        XCTAssertEqual(feed.rows.last?.mark, "read")
        XCTAssertTrue(feed.apply(["tail": 2, "items": [item(0)]], key: "p/alice", reset: false))
        XCTAssertEqual(feed.rows.map(\.message), ["0", "1", "2"])
        XCTAssertNil(feed.revised)
        XCTAssertTrue(feed.apply(["start": 1, "tail": 1], key: "p/alice", reset: false))
        XCTAssertEqual(feed.rows.map(\.message), ["0", "2"])
        XCTAssertTrue(feed.apply(["start": 1, "tail": 1, "items": [a]], key: "p/alice", reset: false))
        XCTAssertEqual(feed.rows.map(\.message), ["0", "1", "2"])
        XCTAssertTrue(feed.apply([:], key: "", reset: true))
        XCTAssertTrue(feed.rows.isEmpty)
    }

    func testLongResult() {
        let line = String(repeating: "远方🌳\n", count: 120)
        let shown = Excerpt.text(line + "Meet 👩🏽‍💻" + line, term: "meet")
        let text = String(shown.characters)
        XCTAssertTrue(text.contains("Meet 👩🏽‍💻"))
        XCTAssertTrue(text.hasPrefix("…") && text.hasSuffix("…"))
        XCTAssertLessThan(text.count, 120)
        XCTAssertFalse(text.prefix(through: text.firstIndex(of: "M") ?? text.startIndex).contains("\n"))
        XCTAssertEqual(String(Excerpt.text("北门见", term: "北门").characters), "北门见")
    }

    func testExportSource() {
        let photo = Picture(path: "/one", name: "map.png", previous: false, next: true)
        let picture = Export(photo)
        XCTAssertTrue(picture.matches(photo))
        XCTAssertNotEqual(picture.id, Export(photo).id)
        XCTAssertFalse(picture.matches(Picture(path: "/two", name: photo.name, previous: true, next: false)))
        var row = item(0)
        row["file"] = true
        row["bytes"] = 4096
        let line = Line(row, revision: 1)
        let document = Export(line)
        XCTAssertTrue(document.matches(line))
        XCTAssertNotEqual(document.id, Export(line).id)
        XCTAssertFalse(document.matches(photo))
        XCTAssertFalse(picture.matches(line))
        row["bytes"] = 8192
        XCTAssertFalse(document.matches(Line(row, revision: 2)))
        row["bytes"] = 4096
        row["key"] = "p/bob/author/0"
        XCTAssertFalse(document.matches(Line(row, revision: 3)))
    }

    @MainActor
    func testThumbnail() throws {
        var value = item(0)
        value["file"] = true
        value["media"] = "image/png"
        value["fileSource"] = "data:image/png;base64,"
        value["width"] = 144
        value["height"] = 72
        let hidden = Line(value, revision: 1)
        XCTAssertTrue(hidden.source.isEmpty)
        XCTAssertEqual(hidden.aspect, 1)
        value["fileVerified"] = true
        XCTAssertEqual(Line(value, revision: 2).aspect, 2)
        value["height"] = 0
        XCTAssertEqual(Line(value, revision: 3).aspect, 1)
        value["height"] = 144
        value["width"] = 72
        value["fileVerified"] = false
        value["fileLocal"] = true
        XCTAssertEqual(Line(value, revision: 4).aspect, 0.5)
    }

    @MainActor
    func testStampCache() {
        let fonts = Lettering(UITraitCollection(preferredContentSizeCategory: .large))
        var calls = 0
        func measured() -> CGSize {
            calls += 1
            return CGSize(width: CGFloat(calls), height: 14)
        }
        XCTAssertEqual(fonts.stamp("12:31", 350, measured).width, 1)
        XCTAssertEqual(fonts.stamp("12:31", 350, measured).width, 1)
        XCTAssertEqual(fonts.stamp("12:31", 140, measured).width, 2)
        XCTAssertEqual(fonts.stamp("已读 · 12:31", 140, measured).width, 3)
        XCTAssertFalse(fonts.fits(UITraitCollection(preferredContentSizeCategory: .extraLarge)))
        for n in 0..<64 { _ = fonts.stamp(String(n), 350, measured) }
        XCTAssertEqual(fonts.stamp("12:31", 350, measured).width, 68)
        XCTAssertEqual(calls, 68)
    }

    @MainActor
    func testReadableReceipts() {
        func light(_ color: UIColor, _ traits: UITraitCollection) -> Double {
            var r: CGFloat = 0, g: CGFloat = 0, b: CGFloat = 0, alpha: CGFloat = 0
            XCTAssertTrue(color.resolvedColor(with: traits).getRed(&r, green: &g, blue: &b, alpha: &alpha))
            XCTAssertEqual(alpha, 1)
            func channel(_ value: Double) -> Double {
                value <= 0.04045 ? value / 12.92 : pow((value + 0.055) / 1.055, 2.4)
            }
            return 0.2126 * channel(Double(r)) + 0.7152 * channel(Double(g)) + 0.0722 * channel(Double(b))
        }
        var worst = 21.0
        for style in [UIUserInterfaceStyle.light, .dark] {
            for contrast in [UIAccessibilityContrast.normal, .high] {
                let traits = UITraitCollection { value in
                    value.userInterfaceStyle = style
                    value.accessibilityContrast = contrast
                }
                for background in [UIColor.outgoing, .incoming] {
                    for color in [UIColor.stamp, .receipt] {
                        let a = light(background, traits)
                        let b = light(color, traits)
                        let ratio = (max(a, b) + 0.05) / (min(a, b) + 0.05)
                        worst = min(worst, ratio)
                        XCTAssertGreaterThanOrEqual(ratio, 4.5)
                    }
                }
            }
        }
        print("Minimum sRGB contrast for time and read marks against bubble fills", worst)
        let geometry = Geometry()
        for category in [UIContentSizeCategory.large, .accessibilityExtraExtraExtraLarge] {
            let traits = UITraitCollection(preferredContentSizeCategory: category)
            for (mark, status) in [("saved", "服务器已收"), ("double", "已解密"), ("read", "已读")] {
                var values = item(3, mark: mark)
                values["mine"] = true
                values["body"] = "好。"
                let line = Line(values, revision: 1)
                let normal = geometry.size(line, width: 320, traits: traits, group: false)
                let words = geometry.size(line, width: 320, traits: traits, group: false, words: true)
                XCTAssertEqual(normal.label, "12:31")
                XCTAssertEqual(words.label, status + " · 12:31")
                XCTAssertFalse(words.info.intersects(words.receipt))
                XCTAssertFalse(words.text.intersects(words.info))
                XCTAssertLessThanOrEqual(words.info.maxY, words.bubble.height)
                XCTAssertLessThanOrEqual(words.receipt.maxX, words.bubble.width)
            }
        }
    }

    @MainActor
    func testReusedBubble() throws {
        let cell = Bubble(frame: CGRect(x: 0, y: 0, width: 390, height: 180))
        let geometry = Geometry()
        let traits = UITraitCollection(preferredContentSizeCategory: .large)
        func render(_ values: Fields, group: Bool = false) -> Metrics {
            let line = Line(values, revision: 1)
            let layout = geometry.size(line, width: 390, traits: traits, group: group)
            cell.show(line, layout: layout, respond: nil)
            return layout
        }
        let text = item(1)
        let first = render(text)
        XCTAssertEqual(cell.bubble.subviews.compactMap { $0 as? UILabel }.count, 2)
        XCTAssertFalse(cell.bubble.subviews.contains { $0 is UIImageView || $0 is Checks })
        var reply = item(2)
        reply["reply"] = "1"
        reply["citation"] = ["name": "Robin", "text": "先去北门"]
        reply["mine"] = true
        let quoted = render(reply)
        let point = CGPoint(x: quoted.bubble.midX, y: quoted.bubble.minY + quoted.quote.midY)
        XCTAssertTrue(cell.containsQuote(point))
        XCTAssertTrue(cell.bubble.subviews.contains { $0 is Checks && !$0.isHidden })
        var file = item(3)
        file["file"] = true
        file["body"] = "report.txt"
        file["bytes"] = 123
        file["sender"] = "Robin"
        file["divider"] = "今天"
        file["boundary"] = true
        let document = render(file, group: true)
        XCTAssertFalse(cell.containsQuote(point))
        XCTAssertEqual(cell.accessibilityHint, "双击选择保存位置")
        var chosen = ""
        cell.activate = { chosen = $0; return true }
        XCTAssertTrue(cell.accessibilityActivate())
        XCTAssertEqual(chosen, cell.id)
        XCTAssertFalse(document.sender.isEmpty)
        XCTAssertFalse(document.avatar.isEmpty)
        XCTAssertTrue(cell.bubble.subviews.contains { $0 is UIImageView && !$0.isHidden })
        var image = file
        image["fileVerified"] = true
        image["fileSource"] = "data:image/png;base64,"
        image["media"] = "image/png"
        let media = render(image)
        XCTAssertFalse(media.photo.isEmpty)
        XCTAssertTrue(media.file.isEmpty)
        cell.prepareForReuse()
        XCTAssertNil(cell.accessibilityLabel)
        XCTAssertNil(cell.accessibilityHint)
        XCTAssertNil(cell.activate)
        let plain = render(text)
        XCTAssertNil(cell.accessibilityHint)
        XCTAssertEqual(first.height, plain.height)
        XCTAssertFalse(cell.containsQuote(point))
        XCTAssertEqual(cell.bubble.subviews.filter { !$0.isHidden }.count, 2)
        XCTAssertFalse(cell.contentView.subviews.contains { $0 is UILabel && !$0.isHidden })
        XCTAssertFalse(cell.accessibilityLabel?.contains("Robin") ?? true)
        XCTAssertFalse(cell.bubble.subviews.contains { $0 is UIImageView && !$0.isHidden })
        XCTAssertFalse(cell.bubble.subviews.contains { $0 is Checks && !$0.isHidden })
    }

    @MainActor
    func testMarkedText() throws {
        XCTAssertTrue(Writer.sending(.keyboardReturnOrEnter, flags: .command))
        XCTAssertTrue(Writer.sending(.keyboardReturnOrEnter, flags: [], event: .command))
        XCTAssertFalse(Writer.sending(.keyboardReturnOrEnter, flags: .shift, event: .command))
        XCTAssertFalse(Writer.sending(.keyboardReturnOrEnter, flags: .command, event: .alternate))
        XCTAssertFalse(Writer.sending(.keyboardReturnOrEnter, flags: .control, event: .command))
        XCTAssertTrue(Writer.sending(.keypadEnter, flags: [.command, .numericPad]))
        XCTAssertFalse(Writer.sending(.keyboardReturnOrEnter, flags: []))
        XCTAssertFalse(Writer.sending(.keyboardReturnOrEnter, flags: [.shift, .command]))
        XCTAssertFalse(Writer.sending(.keyboardEscape, flags: .command))
        let input = Writer()
        var draft = "", composing = false
        let editor = Editor(text: Binding(get: { draft }, set: { draft = $0 }), focus: .constant(false),
                            composing: Binding(get: { composing }, set: { composing = $0 }), submit: {})
        let observer = editor.makeCoordinator()
        input.delegate = observer
        let command = try XCTUnwrap(input.keyCommands?.first { $0.discoverabilityTitle == "发送消息" })
        XCTAssertEqual(command.input, "\r")
        XCTAssertEqual(command.modifierFlags, .command)
        XCTAssertTrue(command.wantsPriorityOverSystemBehavior)
        var sends = 0
        input.submit = { sends += 1 }
        input.setMarkedText("nihao", selectedRange: NSRange(location: 5, length: 0))
        XCTAssertNotNil(input.markedTextRange)
        XCTAssertFalse(input.keyCommands?.contains(where: { $0 === command }) == true)
        input.sendNow(command)
        XCTAssertEqual(sends, 0)
        observer.textViewDidChange(input)
        XCTAssertTrue(composing)
        XCTAssertTrue(draft.isEmpty)
        input.setMarkedText("你好", selectedRange: NSRange(location: 2, length: 0))
        input.unmarkText()
        observer.textViewDidChange(input)
        XCTAssertFalse(composing)
        XCTAssertEqual(draft, "你好")
        XCTAssertTrue(input.keyCommands?.contains(where: { $0 === command }) == true)
        input.sendNow(command)
        XCTAssertEqual(sends, 1)
        let text = String(repeating: "你好 🌐\n", count: 210)
        input.text = text
        observer.textViewDidChange(input)
        XCTAssertEqual(draft, text)
    }

    @MainActor
    func testThreadOrder() throws {
        let list = Threads()
        let a: Fields = ["key": "p/a", "unread": 3, "username": "leaf"]
        let b: Fields = ["key": "g/b", "unread": 7, "muted": true]
        let c: Fields = ["key": "p/c", "unread": 1, "pinned": true]
        XCTAssertTrue(list.replace([a, b]))
        let first = list.rows[0]
        let group = list.rows[1]
        XCTAssertEqual(list.unread, 3)
        XCTAssertTrue(list.update(["items": [c], "order": ["p/c", "g/b", "p/a"]]))
        XCTAssertEqual(list.rows.map(\.id), ["p/c", "g/b", "p/a"])
        XCTAssertTrue(list.rows[1] === group && list.rows[2] === first)
        XCTAssertEqual(list.unread, 4)
        var seen = a
        seen["unread"] = 0
        XCTAssertFalse(list.update(["items": [seen], "order": ["p/missing", "p/a"]]))
        XCTAssertFalse(list.update(["items": [seen], "order": ["p/a", "p/a"]]))
        XCTAssertFalse(list.update(["items": [a, seen]]))
        XCTAssertFalse(list.update(["items": [["key": "p/other"]]]))
        XCTAssertEqual(list.unread, 4)
        XCTAssertEqual(first.badge, 3)
        XCTAssertTrue(list.update(["items": [seen]]))
        XCTAssertEqual(list.unread, 1)
        XCTAssertEqual(first.badge, 0)
        XCTAssertTrue(list.update(["items": [Fields](), "order": ["p/a"]]))
        XCTAssertEqual(list.unread, 0)
        XCTAssertTrue(list.rows.first === first)
        XCTAssertTrue(list.replace([a]))
        XCTAssertFalse(list.rows.first === first)
        XCTAssertTrue(list.replace([]))
        XCTAssertTrue(list.rows.isEmpty)
        XCTAssertEqual(list.unread, 0)
    }

    @MainActor
    func testThreadCost() throws {
        let list = Threads()
        let rows: [Fields] = (0..<2000).map { ["key": "p/" + String($0), "unread": 1] }
        XCTAssertTrue(list.replace(rows))
        let other = list.rows[900]
        let batch: [Fields] = (0..<100).map { i in
            let update: Fields = ["key": "p/1999", "unread": i % 2, "muted": i % 2 == 1]
            return ["items": [update]]
        }
        let options = XCTMeasureOptions()
        options.iterationCount = 5
        measure(metrics: [XCTClockMetric()], options: options) {
            for patch in batch { XCTAssertTrue(list.update(patch)) }
        }
        XCTAssertEqual(list.unread, 1999)
        XCTAssertEqual(list.rows.count, 2000)
        XCTAssertTrue(list.rows[900] === other)
    }

    @MainActor
    func testPatchCost() throws {
        let feed = Transcript()
        let rows = (0..<512).map { item($0) }
        XCTAssertTrue(feed.apply(["items": rows], key: "p/alice", reset: true))
        let batch: [Fields] = (0..<50).map { i in
            ["start": 511, "tail": 0, "items": [item(511, mark: i % 2 == 0 ? "double" : "read")]]
        }
        let options = XCTMeasureOptions()
        options.iterationCount = 5
        measure(metrics: [XCTClockMetric()], options: options) {
            for patch in batch {
                XCTAssertTrue(feed.apply(patch, key: "p/alice", reset: false))
            }
        }
        XCTAssertEqual(feed.rows.count, 512)
        XCTAssertEqual(feed.rows[511].mark, "read")
        XCTAssertEqual(feed.rows[510].revision, 1)
    }
}

final class Native: XCTestCase {
    private enum Failure: Error { case missing, stopped }
    @MainActor
    private func capture(_ name: String) {
        if self.name.contains("testAccount") && !["registered", "signed-out", "returned"].contains(name) { return }
        if self.name.contains("testPasscode") && !["form", "locked", "reopened"].contains(name) { return }
        let data = XCUIScreen.main.screenshot().pngRepresentation
        let attachment = XCTAttachment(data: data, uniformTypeIdentifier: "public.png")
        attachment.name = "View-" + name
        attachment.lifetime = .keepAlways
        add(attachment)
    }

    @MainActor
    private func screen() throws -> XCUIApplication {
        continueAfterFailure = false
        let app = XCUIApplication(bundleIdentifier: "org.cipherchat.mobile")
        guard app.state != .notRunning else { throw Failure.stopped }
        app.activate()
        guard app.wait(for: .runningForeground, timeout: 30) else { throw Failure.stopped }
        return app
    }

    @MainActor @discardableResult
    private func find(_ element: XCUIElement, _ name: String,
                      file: StaticString = #filePath, line: UInt = #line) throws -> XCUIElement {
        guard element.waitForExistence(timeout: 12) else {
            capture(name + "-failure")
            XCTFail("Missing " + name, file: file, line: line)
            throw Failure.missing
        }
        return element
    }

    @MainActor
    private func message(_ app: XCUIApplication, _ part: String) -> XCUIElement {
        app.descendants(matching: .any).matching(NSPredicate(
            format: "identifier BEGINSWITH %@ AND label CONTAINS %@", "message.", part)).firstMatch
    }

    @MainActor
    func testInstallation() throws {
        try inspectInstallation(existing: false)
    }

    @MainActor
    func testRestoredInstallation() throws {
        try inspectInstallation(existing: true)
    }

    @MainActor
    private func inspectInstallation(existing: Bool) throws {
        let app = try screen()
        try find(app.buttons["account.connection"].firstMatch, "about-connection").tap()
        let host = try find(app.textFields["server.host"].firstMatch, "about-host")
        let port = try find(app.textFields["server.port"].firstMatch, "about-port")
        let value = try XCTUnwrap(port.value as? String)
        let button = app.buttons["installation.open"].firstMatch
        if !button.exists || !button.isHittable { app.swipeUp() }
        try find(button, "about-button")
        XCTAssertTrue(button.wait(for: \.isHittable, toEqual: true, timeout: 6))
        button.tap()
        let identity = try find(app.staticTexts["installation.identifier"].firstMatch, "about-identifier")
        XCTAssertEqual(identity.label, "org.cipherchat.mobile")
        let version = try find(app.staticTexts["installation.version"].firstMatch, "about-version")
        XCTAssertTrue(version.label.contains("1.0.0"))
        XCTAssertNotNil(version.label.range(of: "构建 [0-9]+$", options: .regularExpression))
        let record = app.staticTexts["installation.record"].firstMatch
        if !record.exists || !record.isHittable { app.swipeUp() }
        try find(record, "installation-record")
        XCTAssertEqual(record.label, existing ? "已读到原有安装记录" : "本次启动新建了安装记录")
        XCTAssertTrue(record.wait(for: \.isHittable, toEqual: true, timeout: 6))
        capture("version")
        try find(app.buttons["installation.close"].firstMatch, "about-close").tap()
        XCTAssertTrue(identity.waitForNonExistence(timeout: 6))
        if !host.isHittable { app.swipeDown() }
        XCTAssertEqual(host.value as? String, "127.0.0.1")
        XCTAssertEqual(port.value as? String, value)
        try find(app.buttons["server.cancel"].firstMatch, "about-cancel").tap()
        try find(app.buttons["account.connection"].firstMatch, "about-back")
    }

    @MainActor
    func testAccount() throws {
        let app = try screen()
        let tabs = app.tabBars.firstMatch
        let settings = tabs.buttons["设置"].firstMatch
        let username = app.textFields["account.name"].firstMatch
        let submit = app.buttons["account.submit"].firstMatch
        let password = app.secureTextFields["account.password"].firstMatch
        let confirm = app.secureTextFields["account.confirm"].firstMatch
        let account = "maple"
        let secret = String(UUID().uuidString.replacingOccurrences(of: "-", with: "").lowercased().prefix(20))
        let menu = app.segmentedControls.firstMatch.buttons
        try find(menu.element(boundBy: 1), "account-register").tap()
        try find(username, "account-user").tap()
        try typing(app)
        username.typeText(account)
        let name = try find(app.textFields["account.nickname"].firstMatch, "account-nickname")
        name.tap()
        name.typeText("Summer")
        try find(password, "account-pass").tap()
        password.typeText(secret)
        try find(confirm, "account-confirm").tap()
        confirm.typeText(String(secret.prefix(8)))
        try find(app.staticTexts["两次输入的密码不同"].firstMatch, "account-mismatch")
        XCTAssertFalse(submit.isEnabled)
        confirm.typeText(String(secret.dropFirst(8)))
        XCTAssertTrue(submit.wait(for: \.isEnabled, toEqual: true, timeout: 6))
        confirm.typeText("\n")
        try find(settings, "account-inbox")
        XCTAssertTrue(settings.wait(for: \.isHittable, toEqual: true, timeout: 8))
        settings.tap()
        let profile = try find(app.buttons["settings.profile"].firstMatch, "account-settings")
        XCTAssertTrue(profile.label.contains("@" + account))
        capture("registered")
        // 设置的最后一行由系统滚动到附近才会创建。
        let exit = app.buttons["settings.signout"].firstMatch
        if !exit.exists || !exit.isHittable { app.swipeUp() }
        try find(exit, "account-logout")
        XCTAssertTrue(exit.wait(for: \.isHittable, toEqual: true, timeout: 6))
        exit.tap()
        let yes = app.buttons["settings.confirm"].firstMatch
        if yes.waitForExistence(timeout: 3) {
            yes.tap()
        } else {
            let action = app.buttons.matching(NSPredicate(
                format: "label == %@ AND identifier != %@", "退出登录", "settings.signout")).firstMatch
            try find(action, "account-agree").tap()
        }
        try find(username, "account-back")
        XCTAssertEqual(username.value as? String, account)
        XCTAssertFalse(submit.isEnabled)
        XCTAssertFalse(confirm.exists)
        capture("signed-out")
        try find(password, "account-again").tap()
        password.typeText(secret + "\n")
        try find(settings, "account-restored").tap()
        try find(profile, "account-same")
        XCTAssertTrue(profile.label.contains("@" + account))
        capture("returned")
    }

    @MainActor
    func testPasscode() throws {
        let app = try screen()
        let lock = try find(app.buttons["settings.lock"].firstMatch, "pin-settings")
        lock.tap()
        let first = try find(app.secureTextFields["lock.input"].firstMatch, "pin-new")
        let second = try find(app.secureTextFields["lock.confirm"].firstMatch, "pin-again")
        let save = try find(app.buttons["lock.submit"].firstMatch, "pin-save")
        let secret = String(UUID().uuidString.replacingOccurrences(of: "-", with: "").lowercased().prefix(16))
        XCTAssertFalse(save.isEnabled)
        capture("form")
        func fill() throws {
            try find(first, "pin-first").tap()
            first.typeText(secret)
            second.tap()
            second.typeText(secret)
            XCTAssertTrue(save.wait(for: \.isEnabled, toEqual: true, timeout: 6))
        }
        func resume() {
            XCUIDevice.shared.press(.home)
            XCTAssertTrue(app.wait(for: .runningBackground, timeout: 8) || app.state == .runningBackgroundSuspended)
            app.activate()
            XCTAssertTrue(app.wait(for: .runningForeground, timeout: 8))
        }
        try fill()
        resume()
        try find(first, "pin-clear")
        XCTAssertFalse(save.isEnabled)
        try fill()
        if !save.isHittable { app.swipeUp() }
        XCTAssertTrue(save.wait(for: \.isHittable, toEqual: true, timeout: 6))
        save.tap()
        XCTAssertTrue(save.waitForNonExistence(timeout: 12))
        try find(app.buttons["立即锁定"].firstMatch, "pin-enabled")
        resume()
        let entry = try find(app.secureTextFields["unlock.input"].firstMatch, "pin-locked")
        let open = try find(app.buttons["unlock.submit"].firstMatch, "pin-open")
        XCTAssertFalse(lock.exists)
        XCTAssertFalse(app.buttons["thread.robin"].firstMatch.exists)
        XCTAssertFalse(open.isEnabled)
        capture("locked")
        entry.tap()
        entry.typeText(String(secret.prefix(6)))
        XCTAssertTrue(open.wait(for: \.isEnabled, toEqual: true, timeout: 6))
        resume()
        try find(entry, "pin-protected")
        XCTAssertFalse(open.isEnabled)
        entry.tap()
        entry.typeText(secret + "\n")
        try find(app.tabBars.firstMatch.buttons["聊天"].firstMatch, "pin-chats").tap()
        XCTAssertTrue(entry.waitForNonExistence(timeout: 6))
        try find(app.buttons["thread.robin"].firstMatch, "pin-history")
        capture("reopened")
        try find(app.buttons["thread.robin"].firstMatch, "pin-chat").tap()
        try find(app.buttons["chat.attach"].firstMatch, "pin-picker").tap()
        try find(app.buttons["文件"].firstMatch, "pin-documents").tap()
        let browser = try find(named(app, "Recents|最近项目|Browse|浏览"), "pin-file-sheet")
        resume()
        try find(entry, "pin-picker-locked")
        XCTAssertTrue(entry.wait(for: \.isHittable, toEqual: true, timeout: 8))
        XCTAssertTrue(browser.waitForNonExistence(timeout: 5))
        XCTAssertFalse(app.buttons["attachments.send"].firstMatch.exists)
        entry.tap()
        entry.typeText(secret + "\n")
        try find(app.buttons["thread.robin"].firstMatch, "pin-unlocked").tap()
        let attach = try find(app.buttons["chat.attach"].firstMatch, "pin-ready")
        XCTAssertTrue(attach.wait(for: \.isEnabled, toEqual: true, timeout: 6))
        XCTAssertFalse(app.buttons["attachments.send"].firstMatch.exists)
    }

    @MainActor
    func testConnection() throws {
        let app = try screen()
        let modes = app.segmentedControls.firstMatch.buttons
        try find(modes.element(boundBy: 1), "registration").tap()
        let nickname = try find(app.textFields["account.nickname"].firstMatch, "nickname")
        XCTAssertFalse(app.buttons["account.submit"].firstMatch.isEnabled)
        capture("register")
        modes.element(boundBy: 0).tap()
        XCTAssertTrue(nickname.waitForNonExistence(timeout: 6))
        let show = app.buttons["account.connection"].firstMatch
        try find(show, "setup").tap()
        let verify = try find(app.buttons["server.verify"].firstMatch, "probe")
        let identity = try find(app.descendants(matching: .any).matching(identifier: "server.identity").firstMatch, "identity")
        let other = identity.label
        XCTAssertFalse(other.isEmpty)
        XCTAssertFalse(verify.isEnabled)
        capture("pending")
        let cancel = try find(app.buttons["server.cancel"].firstMatch, "cancel")
        cancel.tap()
        XCTAssertTrue(verify.waitForNonExistence(timeout: 6))
        try find(show, "reopen").tap()
        try find(verify, "probe-original")
        let ready = XCTNSPredicateExpectation(predicate: NSPredicate(format: "enabled == true"), object: verify)
        XCTAssertEqual(XCTWaiter.wait(for: [ready], timeout: 6), .completed)
        try find(identity, "original")
        XCTAssertFalse(identity.label.isEmpty)
        XCTAssertNotEqual(identity.label, other)
        XCTAssertEqual(app.textFields["server.host"].firstMatch.value as? String, "127.0.0.1")
        verify.tap()
        let success = try find(app.staticTexts["连接成功，已核对服务器身份"].firstMatch, "connected")
        capture("verified")
        let port = try find(app.textFields["server.port"].firstMatch, "port")
        port.tap()
        port.typeText("1")
        XCTAssertTrue(success.waitForNonExistence(timeout: 6))
        XCTAssertFalse(verify.isEnabled)
        capture("edited")
        cancel.tap()
        XCTAssertTrue(verify.waitForNonExistence(timeout: 6))
        XCTAssertTrue(show.isHittable)
    }

    @MainActor
    func testSwitching() throws {
        let app = try screen()
        XCUIDevice.shared.orientation = .landscapeRight
        let names = [("leaf", "图书馆"), ("sable", "See you"), ("robin", "湖畔 300")]
        for pass in 0..<4 {
            for (name, text) in names {
                let row = app.buttons["thread." + name].firstMatch
                try find(row, "switch-peer").tap()
                let line = try find(message(app, text), "switch-message")
                XCTAssertTrue(line.isHittable)
                for (_, other) in names where text != other {
                    XCTAssertFalse(message(app, other).exists, "previous channel is still visible")
                }
                XCTAssertTrue(app.textViews["chat.input"].firstMatch.isHittable)
                XCTAssertFalse(app.staticTexts["会话已切换，请重新操作"].exists)
                if pass == 0 && name == "robin" { capture("long") }
            }
        }
        capture("switched")
    }

    @MainActor
    func testPagination() throws {
        let app = try screen()
        XCUIDevice.shared.orientation = .landscapeRight
        try find(app.buttons["thread.robin"].firstMatch, "history-row").tap()
        let list = try find(app.collectionViews["chat.timeline"].firstMatch, "history-list")
        let bottom = try find(message(app, "湖畔 300"), "bottom")
        XCTAssertTrue(bottom.isHittable)
        let button = app.buttons["chat.latest"].firstMatch
        let arrived = app.buttons.matching(NSPredicate(
            format: "identifier == %@ AND value CONTAINS %@", "chat.latest", "1 条新消息")).firstMatch
        for _ in 0..<10 {
            list.swipeDown(velocity: .fast)
            if arrived.waitForExistence(timeout: 2) { break }
        }
        try find(arrived, "history-arrival")
        XCTAssertFalse(bottom.exists && bottom.isHittable)
        let hidden = message(app, "新的地图")
        XCTAssertFalse(hidden.exists && hidden.isHittable)
        capture("anchored")
        for _ in 0..<3 { list.swipeDown() }
        XCTAssertTrue(arrived.isHittable)
        let box = list.frame.insetBy(dx: 0, dy: 32)
        let tree = try list.snapshot()
        func labels(_ node: XCUIElementSnapshot) -> [String] {
            if node.identifier == "message.received", box.contains(CGPoint(x: node.frame.midX, y: node.frame.midY)) {
                return [node.label]
            }
            return node.children.flatMap(labels)
        }
        let visible = labels(tree)
        XCTAssertGreaterThan(visible.count, 2)
        let reference = try XCTUnwrap(visible.dropFirst(visible.count / 2).first)
        capture("paged")
        XCUIDevice.shared.orientation = .portrait
        XCTAssertGreaterThan(app.frame.height, app.frame.width)
        XCTAssertTrue(arrived.isHittable)
        let retained = app.descendants(matching: .any).matching(NSPredicate(
            format: "identifier == %@ AND label == %@", "message.received", reference)).firstMatch
        try find(retained, "rotation-anchor")
        XCTAssertTrue(retained.isHittable)
        capture("rotated")
        button.tap()
        let newest = try find(message(app, "新的地图"), "latest-message")
        XCTAssertTrue(button.waitForNonExistence(timeout: 8))
        XCTAssertTrue(newest.isHittable)
        capture("latest")
    }

    @MainActor
    func testScrolling() throws {
        let app = try screen()
        XCUIDevice.shared.orientation = .landscapeRight
        try find(app.buttons["thread.robin"].firstMatch, "scroll-peer").tap()
        let list = try find(app.collectionViews["chat.timeline"].firstMatch, "scroll-list")
        let options = XCTMeasureOptions()
        options.iterationCount = 3
        measure(metrics: [XCTClockMetric(), XCTOSSignpostMetric.scrollingAndDecelerationMetric], options: options) {
            list.swipeDown()
            list.swipeUp()
        }
        capture("measured")
    }

    @MainActor
    func testEarlierSearch() throws {
        let app = try screen()
        XCUIDevice.shared.orientation = .portrait
        try find(app.buttons["room.title"].firstMatch, "archive-title").tap()
        try find(app.buttons["查找聊天记录"].firstMatch, "archive-open").tap()
        try find(app.navigationBars["查找聊天记录"].firstMatch, "archive-sheet")
        let fields = app.searchFields.allElementsBoundByIndex
        let query = try XCTUnwrap(fields.first(where: { $0.isHittable && $0.placeholderValue == "输入关键字" })
            ?? fields.last(where: { $0.isHittable }))
        query.tap()
        try typing(app)
        query.typeText("125\n")
        let empty = try find(app.staticTexts["history.empty"].firstMatch, "empty-scan")
        let more = try find(app.buttons["history.more"].firstMatch, "earlier-page")
        XCTAssertTrue(more.isHittable)
        XCTAssertFalse(app.buttons["history.result"].firstMatch.exists)
        capture("empty")
        more.tap()
        let found = try find(app.buttons["history.result"].firstMatch, "early-result")
        XCTAssertTrue(empty.waitForNonExistence(timeout: 5))
        XCTAssertTrue(found.label.contains("湖畔 125"))
        XCTAssertTrue(found.isHittable)
        capture("early")
        found.tap()
        XCTAssertTrue(found.waitForNonExistence(timeout: 6))
        let line = try find(message(app, "湖畔 125"), "early-message")
        XCTAssertTrue(line.isHittable)
        let end = try find(app.buttons["chat.latest"].firstMatch, "early-latest")
        let map = message(app, "新的地图")
        XCTAssertFalse(map.exists && map.isHittable)
        capture("located")
        end.tap()
        try find(map, "newest-message")
        XCTAssertTrue(end.waitForNonExistence(timeout: 8))
        XCTAssertTrue(map.isHittable)
        capture("recent")
    }

    @MainActor
    private func sidebar() throws -> XCUIApplication {
        let app = try screen()
        XCUIDevice.shared.orientation = .landscapeRight
        try find(app.buttons["thread.leaf"].firstMatch, "sidebar-leaf")
        try find(app.buttons["thread.robin"].firstMatch, "sidebar-robin")
        return app
    }

    @MainActor
    private func dragDocument(_ app: XCUIApplication, to name: String) throws -> XCUIElement {
        let start = try find(app.descendants(matching: .any)["drop.trail"].firstMatch, "drag-source")
        let input = try find(app.textViews["chat.input"].firstMatch, "drag-room")
        let attach = try find(app.buttons["chat.attach"].firstMatch, "drag-trusted")
        XCTAssertTrue(attach.wait(for: \.isEnabled, toEqual: true, timeout: 6))
        print("Drag source and editor", start.elementType.rawValue, start.frame, input.frame)
        XCTAssertEqual(start.label, "trail.txt")
        XCTAssertTrue(start.isHittable)
        XCTAssertTrue(input.isHittable)
        XCTAssertLessThan(start.frame.maxX, input.frame.midX)
        let source = start.coordinate(withNormalizedOffset: CGVector(dx: 0.32, dy: 0.5))
        let target = app.coordinate(withNormalizedOffset: CGVector(dx: 0.68, dy: 0.54))
        source.press(forDuration: 0.9, thenDragTo: target, withVelocity: .slow, thenHoldForDuration: 0.4)
        let person = try find(app.staticTexts["attachments.recipient"].firstMatch, "drag-recipient")
        XCTAssertTrue(person.label.contains(name))
        try find(app.staticTexts["trail.txt"].firstMatch, "drag-file")
        let send = try find(app.buttons["attachments.send"].firstMatch, "drag-confirm")
        XCTAssertTrue(send.isEnabled && send.isHittable)
        return send
    }

    @MainActor
    func testDropCancel() throws {
        let app = try sidebar()
        app.buttons["thread.leaf"].firstMatch.tap()
        try find(message(app, "图书馆"), "drag-leaf")
        let send = try dragDocument(app, to: "叶青")
        capture("review")
        try find(app.buttons["取消"].firstMatch, "drag-cancel").tap()
        XCTAssertTrue(send.waitForNonExistence(timeout: 8))
        XCTAssertFalse(message(app, "trail.txt").exists)
        capture("cancelled")
    }

    @MainActor
    func testDropReview() throws {
        let app = try sidebar()
        app.buttons["thread.robin"].firstMatch.tap()
        try find(message(app, "新的地图"), "drag-robin")
        _ = try dragDocument(app, to: "江野")
        capture("review")
    }

    @MainActor
    func testDropSend() throws {
        let app = try screen()
        let person = try find(app.staticTexts["attachments.recipient"].firstMatch, "drag-confirm-recipient")
        XCTAssertTrue(person.label.contains("江野"))
        let send = try find(app.buttons["attachments.send"].firstMatch, "drag-send")
        send.tap()
        XCTAssertTrue(send.waitForNonExistence(timeout: 8))
        try find(message(app, "trail.txt"), "drag-delivered")
        capture("sent")
    }

    @MainActor
    func testPaste() throws {
        let app = try screen()
        let expected = (1...9).map { "Lake \($0) · 湖畔 🌱" }.joined(separator: "\n")
        let note = try find(message(app, "Lake 9"), "paste-note")
        XCTAssertTrue(note.isHittable)
        note.coordinate(withNormalizedOffset: CGVector(dx: 0.10, dy: 0.52)).press(forDuration: 0.9)
        try find(app.buttons["复制"].firstMatch, "paste-copy").tap()
        try find(app.staticTexts["已复制，剪贴板将在一分钟后清除"].firstMatch, "paste-copied")
        let input = try find(app.textViews["chat.input"].firstMatch, "paste-input")
        input.tap()
        try typing(app)
        let height = input.frame.height
        input.tap()
        let item = try find(named(app, "Paste|粘贴|粘貼"), "paste-menu")
        XCTAssertTrue(item.isHittable)
        item.tap()
        entered(input, expected)
        XCTAssertGreaterThan(input.frame.height, height + 20)
        XCTAssertLessThanOrEqual(input.frame.height, 165)
        let keyboard = app.keyboards.firstMatch
        XCTAssertLessThanOrEqual(input.frame.maxY, keyboard.frame.minY + 2)
        let send = try find(app.buttons["chat.send"].firstMatch, "paste-send")
        XCTAssertTrue(send.isEnabled && send.isHittable)
        input.typeText("7")
        entered(input, expected + "7")
        capture("draft")
        send.tap()
        let reply = try find(message(app, "湖畔 🌱7"), "paste-result")
        XCTAssertLessThanOrEqual(reply.frame.maxY, input.frame.minY + 2)
        XCTAssertFalse(send.isEnabled)
        XCTAssertLessThanOrEqual(input.frame.height, height + 2)
        capture("sent")
    }

    @MainActor
    func testPointer() throws {
        let app = try sidebar()
        let row = app.buttons["thread.robin"].firstMatch
        row.hover()
        capture("hover")
        row.click()
        let line = try find(message(app, "新的地图"), "click-open")
        XCTAssertTrue(row.isHittable && line.isHittable)
        capture("opened")
        // 接收气泡靠左，单元格的中心可能只命中壁纸。
        let point = line.coordinate(withNormalizedOffset: CGVector(dx: 0.12, dy: 0.80))
        print("Message cell and secondary click", line.frame, point.screenPoint)
        point.rightClick()
        let quote = try find(app.buttons["回复"].firstMatch, "right-click")
        XCTAssertTrue(quote.isHittable)
        capture("menu")
        quote.click()
        let cancel = try find(app.buttons["取消回复"].firstMatch, "click-quote")
        cancel.click()
        XCTAssertTrue(cancel.waitForNonExistence(timeout: 6))
        XCTAssertTrue(line.isHittable)
        capture("closed")
    }

    @MainActor
    func testStandardKey() throws {
        // 在普通系统输入框验证全选，独立于聊天编辑器和自定义快捷键。
        let app = try sidebar()
        try find(app.buttons["发起对话"].firstMatch, "standard-add").tap()
        let field = try find(app.textFields["people.username"].firstMatch, "standard-field")
        field.tap()
        try typing(app)
        field.typeText("spring")
        entered(field, "spring")
        capture("before")
        field.typeKey("a", modifierFlags: .command)
        field.typeText("fall")
        capture("after")
        XCTAssertEqual(field.value as? String, "fall")
        try find(app.buttons["完成"].firstMatch, "standard-close").tap()
        XCTAssertTrue(field.waitForNonExistence(timeout: 6))
    }

    @MainActor
    func testNewContactKey() throws {
        let app = try sidebar()
        app.typeKey("n", modifierFlags: .command)
        try find(app.navigationBars["添加好友"].firstMatch, "new-contact")
        try find(app.textFields.firstMatch, "new-name")
        capture("new")
        try find(app.buttons["完成"].firstMatch, "new-dismiss").tap()
        XCTAssertTrue(app.navigationBars["添加好友"].firstMatch.waitForNonExistence(timeout: 6))
    }

    @MainActor
    func testSearchKey() throws {
        let app = try sidebar()
        app.typeKey("f", modifierFlags: .command)
        let search = try find(app.searchFields.firstMatch, "sidebar-search")
        XCTAssertTrue(search.isHittable)
        try typing(app)
        search.typeText("robin")
        XCTAssertTrue(app.buttons["thread.leaf"].firstMatch.waitForNonExistence(timeout: 8))
        XCTAssertTrue(app.buttons["thread.robin"].firstMatch.isHittable)
        capture("filtered")
    }

    @MainActor
    func testEscapeKey() throws {
        let app = try sidebar()
        app.buttons["thread.robin"].firstMatch.tap()
        try find(message(app, "新的地图"), "edit-open")
        let input = try find(app.textViews["chat.input"].firstMatch, "edit-field")
        input.tap()
        try typing(app)
        input.typeText("First\nSecond")
        entered(input, "First\nSecond")
        XCTAssertEqual(input.value as? String, "First\nSecond")
        XCTAssertFalse(message(app, "First").exists)
        capture("multiline")
        input.typeKey(XCUIKeyboardKey.escape, modifierFlags: [])
        XCTAssertTrue(app.keyboards.firstMatch.waitForNonExistence(timeout: 8))
        XCTAssertEqual(input.value as? String, "First\nSecond")
        XCTAssertFalse(message(app, "First").exists)
        capture("hidden")
    }

    @MainActor
    func testFocusedKeys() throws {
        let app = try sidebar()
        app.buttons["thread.robin"].firstMatch.tap()
        try compose(app, focused: true)
    }

    @MainActor
    func testKeys() throws {
        let app = try screen()
        XCUIDevice.shared.orientation = .landscapeRight
        try compose(app, focused: false)
    }

    @MainActor
    private func compose(_ app: XCUIApplication, focused: Bool) throws {
        let latest = try find(message(app, "新的地图"), "keys-thread")
        let input = try find(app.textViews["chat.input"].firstMatch, "keys-input")
        input.tap()
        try typing(app)
        input.typeText("Map 425")
        entered(input, "Map 425")
        XCTAssertEqual(input.value as? String, "Map 425")
        let send = try find(app.buttons["chat.send"].firstMatch, "keys-send")
        XCTAssertTrue(send.isEnabled)
        capture("composed")
        let target: XCUIElement = focused ? input : app
        if focused {
            input.typeKey(XCUIKeyboardKey.return, modifierFlags: .command)
        } else {
            target.typeKey(XCUIKeyboardKey.return.rawValue, modifierFlags: .command)
        }
        let sent = try find(message(app, "Map 425"), "keys-delivered")
        XCTAssertTrue(sent.isHittable && latest.isHittable)
        XCTAssertFalse(send.isEnabled)
        XCTAssertNotEqual(input.value as? String, "Map 425")
        capture("sent")
        target.typeKey(XCUIKeyboardKey.escape.rawValue, modifierFlags: [])
        XCTAssertTrue(app.keyboards.firstMatch.waitForNonExistence(timeout: 8))
        app.typeKey("n", modifierFlags: .command)
        try find(app.navigationBars["添加好友"].firstMatch, "shortcut-add")
        try find(app.textFields.firstMatch, "shortcut-user")
        capture("new")
        try find(app.buttons["完成"].firstMatch, "shortcut-done").tap()
        try find(sent, "shortcut-resume")
        app.typeKey("f", modifierFlags: .command)
        let search = try find(app.searchFields.firstMatch, "shortcut-search")
        XCTAssertTrue(search.isHittable)
        search.typeText("robin")
        XCTAssertTrue(app.buttons["thread.leaf"].firstMatch.waitForNonExistence(timeout: 8))
        XCTAssertTrue(app.buttons["thread.robin"].firstMatch.isHittable && sent.isHittable)
        capture("find")
    }

    @MainActor
    func testTablet() throws {
        let app = try screen()
        let row = try find(app.buttons["thread.robin"].firstMatch, "sidebar")
        let list = app.collectionViews["chat.timeline"].firstMatch
        let title = app.buttons["room.title"].firstMatch
        let input = app.textViews["chat.input"].firstMatch
        let group = app.buttons["thread.group"].firstMatch
        let close = app.buttons["inspector.done"].firstMatch
        XCTAssertFalse(close.exists)
        XCUIDevice.shared.orientation = .portrait
        row.tap()
        try find(message(app, "樱花"), "portrait-message")
        try find(list, "portrait-chat")
        XCTAssertLessThanOrEqual(row.frame.maxX, list.frame.minX + 2)
        XCTAssertGreaterThan(list.frame.width, 300)
        XCTAssertTrue(row.isHittable && input.isHittable)
        capture("portrait")
        try find(title, "portrait-title").tap()
        let done = try find(app.buttons["完成"].firstMatch, "sheet-done")
        try find(app.buttons["安全号码与二维码"].firstMatch, "profile-sheet")
        capture("sheet")
        done.tap()
        try find(input, "portrait-resumed")
        XCUIDevice.shared.orientation = .landscapeRight
        try find(row, "landscape-sidebar")
        XCTAssertGreaterThan(app.frame.width, app.frame.height)
        XCTAssertGreaterThanOrEqual(app.frame.width, 1080)
        XCTAssertTrue(input.isHittable)
        capture("landscape")
        try find(title, "landscape-title").tap()
        try find(close, "inspector")
        let verify = try find(app.buttons["安全号码与二维码"].firstMatch, "profile-pane")
        XCTAssertLessThanOrEqual(row.frame.maxX, list.frame.minX + 2)
        XCTAssertLessThanOrEqual(list.frame.maxX, verify.frame.minX + 2)
        XCTAssertTrue(row.isHittable && input.isHittable && verify.isHittable)
        XCTAssertGreaterThan(list.frame.width, 330)
        capture("triple")
        close.tap()
        try find(group, "group-thread").tap()
        try find(message(app, "带上相机"), "group-message")
        try find(input, "group-input")
        capture("group")
        title.tap()
        try find(close, "group-done")
        XCTAssertTrue(row.isHittable && list.isHittable)
        capture("members")
        close.tap()
        row.tap()
        try find(message(app, "樱花"), "switch-direct")
        XCTAssertFalse(message(app, "带上相机").exists)
        capture("direct")
    }

    @MainActor
    func testDark() throws {
        let app = try screen()
        XCUIDevice.shared.orientation = .landscapeRight
        let friend = try find(app.buttons["thread.robin"].firstMatch, "night-sidebar")
        friend.tap()
        try find(message(app, "樱花"), "night-message")
        let list = try find(app.collectionViews["chat.timeline"].firstMatch, "night-chat")
        let input = try find(app.textViews["chat.input"].firstMatch, "night-input")
        XCTAssertLessThanOrEqual(list.frame.maxY, input.frame.minY + 2)
        capture("night")
        let group = app.buttons["thread.group"].firstMatch
        reveal(group, in: app, below: true)
        try find(group, "night-group")
        XCTAssertTrue(group.isHittable)
        group.tap()
        try find(message(app, "带上相机"), "night-members")
        XCTAssertFalse(app.staticTexts["会话已切换，请重新操作"].exists)
        capture("night-group")
    }

    @MainActor
    private func typing(_ app: XCUIApplication) throws {
        // 空白模拟器第一次打开键盘时，先完成系统滑行输入提示。
        let keyboard = app.keyboards.firstMatch
        let tutorial = app.buttons["Continue"].firstMatch
        if tutorial.waitForExistence(timeout: 3) {
            capture("quickpath")
            tutorial.tap()
        } else if !keyboard.keys.firstMatch.exists {
            let system = XCUIApplication(bundleIdentifier: "com.apple.springboard")
            let tip = system.buttons["Continue"].firstMatch
            if tip.exists && system.staticTexts.matching(NSPredicate(format: "label CONTAINS %@", "sliding your finger")).firstMatch.exists {
                capture("quickpath")
                tip.tap()
            }
        }
        try find(keyboard.keys.firstMatch, "keyboard-keys")
        XCTAssertFalse(app.staticTexts.matching(NSPredicate(format: "label CONTAINS %@", "sliding your finger")).firstMatch.exists)
    }

    @MainActor
    private func entered(_ field: XCUIElement, _ expected: String) {
        let done = XCTNSPredicateExpectation(predicate: NSPredicate(format: "value == %@", expected), object: field)
        XCTAssertEqual(XCTWaiter.wait(for: [done], timeout: 6), .completed)
    }

    @MainActor
    private func reveal(_ item: XCUIElement, in app: XCUIApplication, below: Bool) {
        // 横屏键盘会缩短可见侧栏，只在左栏滚动到目标会话。
        for _ in 0..<4 {
            if item.exists && item.isHittable { return }
            let bounds = app.frame
            let keys = app.keyboards.firstMatch
            let available = keys.exists ? (keys.frame.minY - bounds.minY) / bounds.height : 1
            let top = app.coordinate(withNormalizedOffset: CGVector(dx: 0.12, dy: 0.14))
            let bottom = app.coordinate(withNormalizedOffset: CGVector(dx: 0.12, dy: max(0.28, available - 0.13)))
            let start = below ? bottom : top
            start.press(forDuration: 0.05, thenDragTo: below ? top : bottom)
        }
    }

    @MainActor
    func testDrafts() throws {
        let app = try screen()
        XCUIDevice.shared.orientation = .landscapeRight
        let friend = app.buttons["thread.robin"].firstMatch
        let group = app.buttons["thread.group"].firstMatch
        let input = app.textViews["chat.input"].firstMatch
        let send = app.buttons["chat.send"].firstMatch
        try find(friend, "draft-peer").tap()
        try find(message(app, "樱花"), "draft-direct")
        try find(input, "draft-input").tap()
        try typing(app)
        XCTAssertFalse(send.isEnabled)
        input.typeText("Map 204")
        entered(input, "Map 204")
        XCTAssertEqual(input.value as? String, "Map 204")
        XCTAssertTrue(send.isEnabled)
        capture("writing")
        reveal(group, in: app, below: true)
        XCTAssertTrue(group.isHittable)
        group.tap()
        try find(message(app, "带上相机"), "draft-group")
        try find(input, "draft-other")
        XCTAssertFalse(send.isEnabled)
        XCTAssertNotEqual(input.value as? String, "Map 204")
        input.tap()
        input.typeText("Book 103")
        entered(input, "Book 103")
        XCTAssertEqual(input.value as? String, "Book 103")
        capture("separate")
        reveal(friend, in: app, below: false)
        XCTAssertTrue(friend.isHittable)
        friend.tap()
        try find(message(app, "樱花"), "draft-back")
        XCTAssertEqual(input.value as? String, "Map 204")
        XCTAssertTrue(send.isEnabled)
        XCTAssertFalse(message(app, "Map 204").exists)
        capture("restored")
        reveal(group, in: app, below: true)
        XCTAssertTrue(group.isHittable)
        group.tap()
        try find(message(app, "带上相机"), "draft-other-back")
        XCTAssertEqual(input.value as? String, "Book 103")
        XCTAssertFalse(message(app, "Book 103").exists)
        XCTAssertFalse(app.staticTexts["会话已切换，请重新操作"].exists)
    }

    @MainActor
    private func resize(_ window: XCUIElement, width: CGFloat, height: CGFloat) {
        // 拖动系统窗口的右下角，不在应用内模拟窗口宽度。
        let area = window.frame
        let origin = window.coordinate(withNormalizedOffset: .zero)
        let start = origin.withOffset(CGVector(dx: area.width - 8, dy: area.height - 8))
        let end = origin.withOffset(CGVector(dx: width - 8, dy: height - 8))
        start.press(forDuration: 0.1, thenDragTo: end, withVelocity: .slow, thenHoldForDuration: 0.3)
    }

    @MainActor
    func testWindow() throws {
        let app = try screen()
        XCUIDevice.shared.orientation = .landscapeRight
        let window = try find(app.windows.firstMatch, "workspace-window")
        let row = app.buttons["thread.robin"].firstMatch
        let input = app.textViews["chat.input"].firstMatch
        let title = app.buttons["room.title"].firstMatch
        let list = app.collectionViews["chat.timeline"].firstMatch
        let done = app.buttons["inspector.done"].firstMatch
        let line = message(app, "樱花")
        reveal(row, in: app, below: false)
        try find(row, "workspace-row").tap()
        try find(line, "workspace-start")
        try find(input, "workspace-draft")
        XCTAssertEqual(input.value as? String, "Map 204")
        try find(title, "workspace-title").tap()
        try find(done, "workspace-details")
        let initial = window.frame
        print("Window before resize", initial, list.frame)
        XCTAssertGreaterThanOrEqual(initial.width, 1080)
        capture("wide")
        resize(window, width: 520, height: initial.height - 38)
        let closed = done.waitForNonExistence(timeout: 6)
        capture("compact")
        print("Window after shrinking", window.frame, list.frame)
        XCTAssertTrue(closed)
        XCTAssertLessThan(window.frame.width, 700)
        XCTAssertFalse(row.exists && row.isHittable)
        try find(line, "workspace-compact")
        XCTAssertTrue(input.isHittable && line.isHittable)
        XCTAssertEqual(input.value as? String, "Map 204")
        XCTAssertLessThanOrEqual(list.frame.maxY, input.frame.minY + 2)
        resize(window, width: initial.width - 14, height: initial.height - 14)
        let reopened = row.waitForExistence(timeout: 6)
        capture("expanded")
        print("Window expanded", window.frame, list.frame)
        XCTAssertTrue(reopened && row.isHittable)
        XCTAssertGreaterThanOrEqual(window.frame.width, 700)
        XCTAssertLessThanOrEqual(row.frame.maxX, list.frame.minX + 2)
        XCTAssertTrue(input.isHittable && line.isHittable)
        XCTAssertEqual(input.value as? String, "Map 204")
        XCTAssertFalse(done.exists || message(app, "Map 204").exists)
    }

    @MainActor
    func testDirectory() throws {
        let app = try screen()
        let tabs = app.tabBars.firstMatch
        let move = app.buttons["处理"].firstMatch
        let row = try find(app.buttons["thread.robin"].firstMatch, "ready-inbox")
        XCTAssertTrue(row.isHittable)
        let contacts = try find(tabs.buttons["联系人"].firstMatch, "contacts-tab")
        XCTAssertTrue(contacts.wait(for: \.isHittable, toEqual: true, timeout: 6))
        capture("before")
        contacts.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.5)).tap()
        try find(app.navigationBars["联系人"].firstMatch, "contacts-title")
        try find(app.buttons["friend.robin"].firstMatch, "known-user")
        try find(move, "incoming-request")
        capture("people")
        move.tap()
        try find(app.buttons["接受申请"].firstMatch, "accept").tap()
        XCTAssertTrue(move.waitForNonExistence(timeout: 8))
        try find(app.buttons["friend.indigo"].firstMatch, "accepted-contact")
        capture("accepted")
        try find(tabs.buttons["设置"].firstMatch, "settings-tab").tap()
        try find(app.buttons["安全中心"].firstMatch, "settings-audit")
        try find(app.buttons["settings.lock"].firstMatch, "settings-lock")
        capture("preferences")
        try find(tabs.buttons["聊天"].firstMatch, "chats-tab").tap()
        try find(app.buttons["thread.group"].firstMatch, "group-row")
    }

    @MainActor
    func testLookup() throws {
        let app = try screen()
        let contacts = try find(app.tabBars.firstMatch.buttons["联系人"].firstMatch, "lookup-tab")
        XCTAssertTrue(contacts.wait(for: \.isHittable, toEqual: true, timeout: 6))
        contacts.coordinate(withNormalizedOffset: CGVector(dx: 0.5, dy: 0.5)).tap()
        try find(app.buttons["people.add"].firstMatch, "lookup-add").tap()
        let name = try find(app.textFields["people.username"].firstMatch, "lookup-name")
        let search = try find(app.buttons["people.find"].firstMatch, "lookup-search")
        name.tap()
        try typing(app)
        name.typeText("@Ke")
        entered(name, "@Ke")
        XCTAssertFalse(search.isEnabled)
        name.typeText("ViN")
        entered(name, "@KeViN")
        XCTAssertTrue(search.wait(for: \.isEnabled, toEqual: true, timeout: 6))
        search.tap()
        let send = try find(app.buttons["发送好友申请"].firstMatch, "lookup-result")
        let identity = try find(app.descendants(matching: .any)["people.result"].firstMatch, "lookup-person")
        XCTAssertTrue(identity.label.contains("@kevin") && identity.label.contains("林越"))
        capture("matched")
        send.tap()
        let waiting = try find(app.descendants(matching: .any)["people.waiting"].firstMatch, "lookup-sent")
        XCTAssertEqual(waiting.label, "已发送申请")
        XCTAssertTrue(send.waitForNonExistence(timeout: 6))
        capture("waiting")
    }

    @MainActor
    func testAccepted() throws {
        let app = try screen()
        let start = try find(app.buttons["发消息"].firstMatch, "lookup-accepted")
        XCTAssertFalse(app.buttons["发送好友申请"].firstMatch.exists)
        capture("ready")
        start.tap()
        let title = try find(app.buttons["room.title"].firstMatch, "new-room")
        XCTAssertTrue(title.label.contains("林越"))
        XCTAssertFalse(app.navigationBars["添加好友"].firstMatch.exists)
        capture("conversation")
    }

    @MainActor
    func testProfile() throws {
        let app = try screen()
        let tab = try find(app.tabBars.firstMatch.buttons["设置"].firstMatch, "profile-tab")
        XCTAssertTrue(tab.wait(for: \.isHittable, toEqual: true, timeout: 6))
        tab.tap()
        let row = try find(app.buttons["settings.profile"].firstMatch, "profile-open")
        XCTAssertTrue(row.label.contains("林夏") && row.label.contains("@phone"))
        row.tap()
        let name = try find(app.textFields["profile.name"].firstMatch, "profile-nickname")
        let glyph = try find(app.textFields["profile.glyph"].firstMatch, "profile-symbol")
        let bio = try find(app.descendants(matching: .any)["profile.bio"].firstMatch, "profile-info")
        let save = try find(app.buttons["profile.save"].firstMatch, "profile-commit")
        entered(name, "林夏")
        XCTAssertFalse(save.isEnabled)
        name.coordinate(withNormalizedOffset: CGVector(dx: 0.85, dy: 0.5)).tap()
        try typing(app)
        name.typeText("7")
        entered(name, "林夏7")
        glyph.tap()
        glyph.typeText("L")
        entered(glyph, "L")
        bio.tap()
        bio.typeText("Lake")
        entered(bio, "Lake")
        XCTAssertTrue(save.wait(for: \.isEnabled, toEqual: true, timeout: 6))
        if !save.isHittable { app.swipeUp() }
        XCTAssertTrue(save.wait(for: \.isHittable, toEqual: true, timeout: 6))
        capture("editing")
        save.tap()
        XCTAssertTrue(save.wait(for: \.isEnabled, toEqual: false, timeout: 8))
        try find(app.buttons["完成"].firstMatch, "profile-close").tap()
        try find(row, "profile-returned")
        XCTAssertTrue(row.label.contains("林夏7") && row.label.contains("@phone"))
        capture("updated")
    }

    @MainActor
    func testInbox() throws {
        let app = try screen()
        let row = try find(app.buttons["thread.robin"].firstMatch, "pinned")
        let group = try find(app.buttons["thread.group"].firstMatch, "joined")
        let muted = try find(app.buttons["thread.sable"].firstMatch, "muted")
        let filter = app.buttons["筛选会话"].firstMatch
        XCTAssertTrue(row.isHittable && group.isHittable && muted.isHittable)
        XCTAssertLessThan(row.frame.minY, muted.frame.minY)
        capture("recent")
        muted.press(forDuration: 0.9)
        let unmute = try find(app.buttons["取消静音"].firstMatch, "unmute")
        try find(app.buttons["置顶"].firstMatch, "pin")
        capture("actions")
        unmute.tap()
        try find(filter, "filter").tap()
        try find(app.buttons["群聊"].firstMatch, "group-filter").tap()
        XCTAssertTrue(row.waitForNonExistence(timeout: 6))
        XCTAssertFalse(muted.exists)
        XCTAssertTrue(group.isHittable)
        capture("groups")
        group.tap()
        try find(message(app, "带上相机"), "group-received")
        try find(message(app, "咖啡店"), "group-sent")
        capture("group")
        let edge = app.coordinate(withNormalizedOffset: CGVector(dx: 0.005, dy: 0.52))
        edge.press(forDuration: 0.05, thenDragTo: app.coordinate(withNormalizedOffset: CGVector(dx: 0.88, dy: 0.52)))
        try find(filter, "back-filter").tap()
        try find(app.buttons["全部会话"].firstMatch, "reset-filter").tap()
        try find(muted, "recovered-row")
        muted.press(forDuration: 0.9)
        try find(app.buttons["静音"].firstMatch, "restored-action").tap()
        let search = try find(app.searchFields.firstMatch, "inbox-search")
        search.tap()
        try typing(app)
        search.typeText("robin")
        XCTAssertTrue(muted.waitForNonExistence(timeout: 6))
        XCTAssertFalse(group.exists)
        XCTAssertTrue(row.isHittable)
        capture("search")
        row.tap()
        try find(message(app, "樱花"), "from-search")
        XCTAssertFalse(message(app, "咖啡店").exists)
        XCTAssertFalse(app.staticTexts["会话已切换，请重新操作"].exists)
    }

    @MainActor
    func testConversation() throws {
        let app = try screen()
        let row = app.buttons["thread.robin"].firstMatch
        try find(row, "inbox")
        capture("list")
        row.tap()
        let input = app.textViews["chat.input"].firstMatch
        try find(input, "input")
        let title = app.buttons["room.title"].firstMatch
        let list = try find(app.collectionViews["chat.timeline"].firstMatch, "collection")
        XCTAssertGreaterThan(list.frame.height, 100)
        XCTAssertLessThanOrEqual(list.frame.maxY, input.frame.minY + 2)
        capture("conversation")
        let received = message(app, "樱花")
        try find(received, "received")
        received.coordinate(withNormalizedOffset: CGVector(dx: 0.28, dy: 0.5)).press(forDuration: 0.9)
        let reply = try find(app.buttons["回复"].firstMatch, "reply")
        capture("context")
        reply.tap()
        try find(app.buttons["取消回复"].firstMatch, "citation")
        input.tap()
        try typing(app)
        let keyboard = app.keyboards.firstMatch
        input.typeText("Meet at nine")
        capture("keyboard")
        XCTAssertLessThanOrEqual(list.frame.maxY, input.frame.minY + 2)
        if app.keyboards.firstMatch.exists {
            XCTAssertLessThanOrEqual(input.frame.maxY, app.keyboards.firstMatch.frame.minY + 2)
        }
        let send = try find(app.buttons["chat.send"].firstMatch, "send")
        XCTAssertTrue(send.isEnabled)
        send.tap()
        let mine = app.descendants(matching: .any).matching(NSPredicate(
            format: "identifier == %@ AND label CONTAINS %@", "message.sent", "Meet at nine")).firstMatch
        try find(mine, "reply-sent")
        capture("sent")
        list.coordinate(withNormalizedOffset: CGVector(dx: 0.92, dy: 0.2)).tap()
        try find(title, "title").tap()
        try find(app.buttons["完成"].firstMatch, "info")
        capture("details")
        app.buttons["完成"].firstMatch.tap()
        try find(input, "returned")
        XCUIDevice.shared.press(.home)
        XCTAssertTrue(app.wait(for: .runningBackground, timeout: 15) || app.state == .runningBackgroundSuspended)
        app.activate()
        try find(input, "resume")
        XCTAssertTrue(mine.exists)
        capture("resumed")
    }

    @MainActor
    func testCreateGroup() throws {
        let app = try screen()
        try find(app.buttons["新建对话"].firstMatch, "create-menu").tap()
        try find(app.buttons["发起群聊"].firstMatch, "create-group").tap()
        let create = try find(app.buttons["group.submit"].firstMatch, "create-button")
        let row = try find(app.buttons["group.friend.robin"].firstMatch, "create-contact")
        entered(row, "未选择")
        XCTAssertFalse(create.isEnabled)
        row.tap()
        entered(row, "已选择")
        XCTAssertFalse(create.isEnabled)
        let name = try find(app.textFields["group.name"].firstMatch, "create-name")
        name.tap()
        try typing(app)
        name.typeText("Lake204")
        entered(name, "Lake204")
        XCTAssertTrue(create.wait(for: \.isEnabled, toEqual: true, timeout: 6))
        capture("choice")
        create.tap()
        XCTAssertTrue(create.waitForNonExistence(timeout: 12))
        let title = try find(app.buttons["room.title"].firstMatch, "created-title")
        XCTAssertTrue(title.label.contains("Lake204"))
        capture("welcome")
    }

    @MainActor
    private func editGroup(_ app: XCUIApplication) throws -> XCUIElement {
        try find(app.buttons["room.title"].firstMatch, "edit-title").tap()
        try find(app.navigationBars["群聊资料"].firstMatch, "edit-details")
        let edit = try find(app.buttons["编辑群资料"].firstMatch, "edit-action")
        if !edit.isHittable { app.swipeUp() }
        XCTAssertTrue(edit.wait(for: \.isHittable, toEqual: true, timeout: 6))
        edit.tap()
        let field = try find(app.textFields["group.avatar"].firstMatch, "edit-avatar")
        entered(try find(app.textFields["group.name"].firstMatch, "edit-name"), "Lake204")
        return field
    }

    @MainActor
    func testSendGroup() throws {
        let app = try screen()
        try find(message(app, "在长桥集合"), "joined-line")
        let input = try find(app.textViews["chat.input"].firstMatch, "group-editor")
        let send = try find(app.buttons["chat.send"].firstMatch, "group-send")
        XCTAssertFalse(send.isEnabled)
        input.tap()
        input.typeText("Meet at 10")
        entered(input, "Meet at 10")
        XCTAssertTrue(send.wait(for: \.isEnabled, toEqual: true, timeout: 6))
        send.tap()
        try find(message(app, "Meet at 10"), "group-sent")
        XCTAssertTrue(send.wait(for: \.isEnabled, toEqual: false, timeout: 6))
        capture("thread")
        let avatar = try editGroup(app)
        let save = try find(app.buttons["group.submit"].firstMatch, "edit-save")
        avatar.tap()
        avatar.typeText("N")
        entered(avatar, "N")
        XCTAssertTrue(save.isEnabled)
        capture("edit")
        save.tap()
        XCTAssertTrue(save.waitForNonExistence(timeout: 8))
        try find(message(app, "Meet at 10"), "saved-thread")
    }

    @MainActor
    func testReopenGroup() throws {
        let app = try screen()
        let field = try editGroup(app)
        entered(field, "N")
        let save = try find(app.buttons["group.submit"].firstMatch, "reopen-save")
        XCTAssertTrue(save.isEnabled)
        capture("current")
    }

    @MainActor
    func testStaleGroup() throws {
        let app = try screen()
        try find(app.staticTexts["会话或群成员已变化，请重新打开后确认。"].firstMatch, "stale-message")
        let save = try find(app.buttons["group.submit"].firstMatch, "stale-save")
        XCTAssertFalse(save.isEnabled)
        capture("changed")
        try find(app.buttons["取消"].firstMatch, "cancel-edit").tap()
        XCTAssertTrue(save.waitForNonExistence(timeout: 8))
        try find(message(app, "Meet at 10"), "after-change")
        capture("preserved")
    }

    @MainActor
    func testLeaveCreatedGroup() throws {
        let app = try screen()
        try find(message(app, "徒步路线"), "joined-room")
        try find(message(app, "带上相机"), "joined-peer")
        capture("created")
        // 新群先用系统返回按钮，补收后的私聊仍用屏幕边缘手势返回。
        let back = try find(app.navigationBars.firstMatch.buttons.element(boundBy: 0), "group-back")
        XCTAssertTrue(back.isHittable && back.frame.midX < app.frame.width / 3)
        back.tap()
        let direct = try find(app.buttons["thread.robin"].firstMatch, "leave-contact")
        let group = try find(app.buttons["thread.group"].firstMatch, "leave-room")
        XCTAssertTrue(direct.isHittable && group.isHittable)
        XCTAssertFalse(message(app, "徒步路线").exists)
        capture("inbox")
    }

    @MainActor
    func testRecoveredChat() throws {
        let app = try screen()
        let direct = try find(app.buttons["thread.robin"].firstMatch, "offline-contact")
        let group = try find(app.buttons["thread.group"].firstMatch, "offline-room")
        XCTAssertTrue(direct.isHittable && group.isHittable)
        XCTAssertFalse(app.staticTexts["正在重新连接"].firstMatch.exists)
        capture("unread")
        direct.tap()
        let line = try find(message(app, "回程的车票"), "queued-private")
        XCTAssertTrue(line.isHittable)
        XCTAssertFalse(message(app, "集合地点改到").exists)
        try find(message(app, "北门的樱花"), "private-history")
        capture("private")
    }

    @MainActor
    func testRecoveredGroup() throws {
        let app = try screen()
        try find(message(app, "回程的车票"), "reopened-private")
        let edge = app.coordinate(withNormalizedOffset: CGVector(dx: 0.005, dy: 0.52))
        edge.press(forDuration: 0.05, thenDragTo: app.coordinate(withNormalizedOffset: CGVector(dx: 0.88, dy: 0.52)))
        try find(app.buttons["thread.group"].firstMatch, "open-queued-group").tap()
        let line = try find(message(app, "集合地点改到"), "queued-group")
        XCTAssertTrue(line.isHittable)
        XCTAssertFalse(message(app, "回程的车票").exists)
        try find(message(app, "徒步路线"), "room-history")
        capture("group")
    }

    @MainActor
    func testUpgrade() throws {
        let app = try screen()
        let row = try find(app.buttons["thread.tablet"].firstMatch, "restored-friend")
        let group = try find(app.buttons["thread.group"].firstMatch, "restored-room")
        capture("inbox")
        row.tap()
        try find(message(app, "已经到北门"), "offline-line")
        try find(message(app, "九点在北门"), "old-reply")
        try find(message(app, "湖边"), "old-outgoing")
        try find(app.textViews["chat.input"].firstMatch, "restored-input")
        capture("direct")
        let edge = app.coordinate(withNormalizedOffset: CGVector(dx: 0.005, dy: 0.52))
        edge.press(forDuration: 0.05, thenDragTo: app.coordinate(withNormalizedOffset: CGVector(dx: 0.88, dy: 0.52)))
        try find(group, "edge-back")
        XCTAssertTrue(group.isHittable)
        group.tap()
        try find(message(app, "小组徒步"), "restored-plan")
        try find(message(app, "带上相机"), "restored-response")
        try find(app.textViews["chat.input"].firstMatch, "restored-composer")
        XCTAssertFalse(app.staticTexts["会话已切换，请重新操作"].exists)
        capture("restored-group")
    }

    @MainActor
    func testPartner() throws {
        let app = try screen()
        XCUIDevice.shared.orientation = .landscapeRight
        let row = try find(app.buttons["thread.phone"].firstMatch, "native-peer")
        row.tap()
        try find(message(app, "新版已安装"), "received-new")
        try find(message(app, "trail.txt"), "received-doc")
        try find(message(app, "lake.png"), "sent-picture")
        capture("received")
        try find(app.buttons["thread.group"].firstMatch, "retained-room").tap()
        try find(message(app, "新版 iPhone"), "native-group")
        try find(message(app, "badge.png"), "native-photo")
        try find(message(app, "kit.bin"), "native-doc")
        XCTAssertFalse(app.staticTexts["会话已切换，请重新操作"].exists)
        capture("group-received")
    }

    @MainActor
    func testMedia() throws {
        let app = try screen()
        let file = try find(message(app, "kit.bin"), "download-file")
        let image = try find(message(app, "badge.png"), "download-image")
        XCTAssertTrue(file.isHittable && image.isHittable)
        capture("files")
        image.coordinate(withNormalizedOffset: CGVector(dx: 0.27, dy: 0.5)).tap()
        let viewer = try find(app.scrollViews["viewer.canvas"].firstMatch, "photo")
        try find(app.buttons["viewer.close"].firstMatch, "close")
        capture("image")
        let export = try find(app.buttons["viewer.export"].firstMatch, "image-export")
        export.tap()
        let proceed = try find(app.buttons["export.proceed"].firstMatch, "image-proceed")
        let warning = try find(named(app, ".*不再受 CipherChat.*"), "image-privacy")
        XCTAssertTrue(warning.isHittable && proceed.isHittable)
        capture("export")
        try find(app.buttons["export.cancel"].firstMatch, "image-cancel").tap()
        XCTAssertTrue(proceed.waitForNonExistence(timeout: 8))
        XCTAssertTrue(export.wait(for: \.isHittable, toEqual: true, timeout: 8))
        XCTAssertTrue(viewer.isHittable)
        viewer.doubleTap()
        let enlarged = XCTNSPredicateExpectation(predicate: NSPredicate(format: "value == %@", "250%"), object: viewer)
        XCTAssertEqual(XCTWaiter.wait(for: [enlarged], timeout: 5), .completed)
        capture("zoom")
        viewer.doubleTap()
        let restored = XCTNSPredicateExpectation(predicate: NSPredicate(format: "value == %@", "100%"), object: viewer)
        XCTAssertEqual(XCTWaiter.wait(for: [restored], timeout: 5), .completed)
        viewer.swipeDown()
        XCTAssertTrue(viewer.waitForNonExistence(timeout: 6))
        try find(image, "thumbnail")
        capture("thumbnail")
        let cell = try find(message(app, "今天的云"), "multiline")
        let start = cell.coordinate(withNormalizedOffset: CGVector(dx: 0.20, dy: 0.6))
        let end = cell.coordinate(withNormalizedOffset: CGVector(dx: 0.64, dy: 0.6))
        start.press(forDuration: 0.06, thenDragTo: end)
        let cancel = try find(app.buttons["取消回复"].firstMatch, "swipe")
        capture("swipe")
        cancel.tap()
        XCTAssertTrue(cancel.waitForNonExistence(timeout: 6))
        let list = try find(app.collectionViews["chat.timeline"].firstMatch, "return-list")
        list.coordinate(withNormalizedOffset: CGVector(dx: 0.96, dy: 0.45)).tap()
    }

    @MainActor
    func testTools() throws {
        let app = try screen()
        let title = app.buttons["room.title"].firstMatch
        let more = app.buttons["完成"].firstMatch
        let input = app.textViews["chat.input"].firstMatch
        let list = app.collectionViews["chat.timeline"].firstMatch
        let latest = app.buttons["chat.latest"].firstMatch
        try find(title, "tool-title").tap()
        try find(app.buttons["安全号码与二维码"].firstMatch, "open-number").tap()
        let qr = app.descendants(matching: .any).matching(identifier: "safety.qr").firstMatch
        XCTAssertTrue(qr.waitForExistence(timeout: 12))
        XCTAssertTrue(qr.isHittable)
        XCTAssertTrue(app.buttons["从照片核验二维码"].firstMatch.exists)
        XCTAssertTrue(more.isHittable)
        more.tap()
        XCTAssertTrue(qr.waitForNonExistence(timeout: 6))
        try find(input, "tool-back")
        try find(title, "search-title").tap()
        try find(app.buttons["查找聊天记录"].firstMatch, "history").tap()
        let query = try find(app.searchFields.firstMatch, "query")
        query.tap()
        query.typeText("Meet\n")
        let result = try find(app.buttons["history.result"].firstMatch, "match")
        XCTAssertTrue(result.label.contains("Meet at nine"))
        capture("results")
        XCTAssertTrue(result.isHittable)
        result.tap()
        XCTAssertTrue(result.waitForNonExistence(timeout: 6))
        let mine = app.descendants(matching: .any).matching(NSPredicate(
            format: "identifier == %@ AND label CONTAINS %@", "message.sent", "Meet at nine")).firstMatch
        try find(mine, "found-reply")
        XCTAssertTrue(mine.isHittable)
        XCTAssertTrue(latest.isHittable)
        capture("found")
        mine.coordinate(withNormalizedOffset: CGVector(dx: 0.75, dy: 0.23)).tap()
        let flower = app.descendants(matching: .any).matching(NSPredicate(
            format: "identifier == %@ AND label CONTAINS %@", "message.received", "樱花")).firstMatch
        try find(flower, "original")
        XCTAssertTrue(flower.isHittable)
        XCTAssertLessThanOrEqual(flower.frame.midY, list.frame.midY + 25)
        capture("original")
        latest.tap()
        XCTAssertTrue(latest.waitForNonExistence(timeout: 6))
        let note = try find(message(app, "书签"), "bookmark")
        XCTAssertTrue(note.isHittable)
        let point = note.coordinate(withNormalizedOffset: CGVector(dx: 0.22, dy: 0.5))
        point.press(forDuration: 0.9)
        try find(app.buttons["复制"].firstMatch, "copy").tap()
        try find(app.staticTexts["已复制，剪贴板将在一分钟后清除"].firstMatch, "copied")
        capture("copied")
        point.press(forDuration: 0.9)
        try find(app.buttons["在本机删除"].firstMatch, "erase-option").tap()
        let erase = try find(app.buttons["删除"].firstMatch, "confirm-erase")
        capture("delete")
        erase.tap()
        XCTAssertTrue(note.waitForNonExistence(timeout: 8))
        XCTAssertTrue(message(app, "lake.png").isHittable)
    }

    @MainActor
    private func named(_ app: XCUIApplication, _ pattern: String) -> XCUIElement {
        app.descendants(matching: .any).matching(NSPredicate(format: "label MATCHES[c] %@", pattern)).firstMatch
    }

    @MainActor
    private func option(_ app: XCUIApplication, _ name: String, _ stage: String, scroll: Int = 2) throws -> XCUIElement {
        let row = named(app, name)
        if row.waitForExistence(timeout: 4), row.isHittable { return row }
        for _ in 0..<scroll {
            app.swipeUp()
            if row.waitForExistence(timeout: 1), row.isHittable { return row }
        }
        capture(stage + "-missing")
        XCTFail("System option unavailable: " + stage)
        throw Failure.missing
    }

    @MainActor
    func testSystemContrast() throws {
        let app = try screen()
        let settings = XCUIApplication(bundleIdentifier: "com.apple.Preferences")
        settings.launch()
        XCTAssertTrue(settings.wait(for: .runningForeground, timeout: 15))
        try option(settings, "Accessibility", "accessibility", scroll: 4).tap()
        try option(settings, "Display.*Text Size", "contrast-panel").tap()
        for (name, stage) in [("Increase Contrast", "contrast"), ("Differentiate Without Color", "differentiate")] {
            let control = settings.switches.matching(NSPredicate(format: "label BEGINSWITH[c] %@", name)).firstMatch
            if !control.waitForExistence(timeout: 2) || !control.isHittable { settings.swipeUp() }
            try find(control, stage)
            XCTAssertTrue(control.isHittable)
            if control.value as? String != "1" {
                control.coordinate(withNormalizedOffset: CGVector(dx: 0.91, dy: 0.5)).tap()
            }
            let on = XCTNSPredicateExpectation(predicate: NSPredicate(format: "value == '1'"), object: control)
            XCTAssertEqual(XCTWaiter.wait(for: [on], timeout: 5), .completed)
        }
        capture("enabled")
        app.activate()
        XCTAssertTrue(app.wait(for: .runningForeground, timeout: 15))
        try find(app.buttons["thread.robin"].firstMatch, "contrast-contact").tap()
        let row = try find(message(app, "好，九点见"), "contrast-ticks")
        XCTAssertTrue(row.isHittable)
        try find(message(app, "回程的车票"), "contrast-history")
        capture("marks")
    }

    @MainActor
    func testPinyinSettings() throws {
        continueAfterFailure = false
        let settings = XCUIApplication(bundleIdentifier: "com.apple.Preferences")
        settings.launch()
        XCTAssertTrue(settings.wait(for: .runningForeground, timeout: 15))
        try option(settings, "General", "general").tap()
        try option(settings, "Keyboards?", "keyboard").tap()
        // 标题和首行都叫 Keyboards，只点导航栏下的设置项。
        let matches = settings.descendants(matching: .any).matching(NSPredicate(
            format: "label ==[c] %@ OR identifier ==[c] %@", "Keyboards", "Keyboards"))
        let top = settings.navigationBars.firstMatch.frame.maxY
        let options = matches.allElementsBoundByIndex.filter { $0.isHittable && $0.frame.minY >= top - 1 }
        guard let item = options.first else {
            capture("keyboard-list-missing")
            XCTFail("Missing keyboard list row below the navigation bar")
            throw Failure.missing
        }
        item.tap()
        capture("keyboards")
        let pattern = ".*(Pinyin|简体拼音|拼音|Chinese.*Simplified).*"
        if !named(settings, pattern).waitForExistence(timeout: 2) {
            try option(settings, "Add New Keyboard.*", "new-keyboard", scroll: 0).tap()
            let filter = settings.searchFields.firstMatch
            if filter.waitForExistence(timeout: 2), filter.isHittable {
                filter.tap()
                filter.typeText("Chinese")
            }
            try option(settings, "Chinese.*Simplified.*", "chinese", scroll: 7).tap()
            let pinyin = try option(settings, "Pinyin.*QWERTY.*", "qwerty", scroll: 0)
            if !pinyin.isSelected { pinyin.tap() }
            let done = try find(settings.buttons["Done"].firstMatch, "accept-keyboard")
            if !done.isEnabled { pinyin.tap() }
            XCTAssertTrue(done.isEnabled)
            capture("pinyin")
            done.tap()
            let keep = named(settings, "Keep.*English.*|Use English")
            if keep.waitForExistence(timeout: 3), keep.isHittable { keep.tap() }
        }
        try find(named(settings, pattern), "pinyin-installed")
        capture("installed")
    }

    @MainActor
    func testPinyin() throws {
        let app = try screen()
        try find(app.buttons["thread.robin"].firstMatch, "pinyin-thread").tap()
        let input = try find(app.textViews["chat.input"].firstMatch, "pinyin-input")
        let send = try find(app.buttons["chat.send"].firstMatch, "pinyin-submit")
        let list = try find(app.collectionViews["chat.timeline"].firstMatch, "pinyin-list")
        input.tap()
        let tutorial = app.buttons["Continue"].firstMatch
        if tutorial.waitForExistence(timeout: 3) { tutorial.tap() }
        let keyboard = try find(app.keyboards.firstMatch, "software-keyboard")
        try find(keyboard.keys.firstMatch, "keycap")
        capture("before")
        let globe = keyboard.descendants(matching: .any).matching(NSPredicate(
            format: "identifier == %@ OR label MATCHES[c] %@", "NextKeyboard", "Next keyboard|Change keyboard|Switch keyboard|Globe|切换键盘")).firstMatch
        if globe.exists && globe.isHittable {
            globe.press(forDuration: 1)
        } else {
            let outside = named(app, "Next keyboard|Change keyboard|Switch keyboard|Globe|切换键盘")
            if outside.exists && outside.isHittable {
                outside.press(forDuration: 1)
            } else {
                // 地球键位于系统键盘下方，键盘元素左下角其实是数字键。
                let frame = app.frame
                let extra = frame.maxY - keyboard.frame.maxY
                XCTAssertGreaterThan(extra, 24)
                let dx = min(42, frame.width * 0.105)
                let dy = keyboard.frame.maxY - frame.minY + min(20, extra * 0.4)
                let origin = app.coordinate(withNormalizedOffset: .zero)
                origin.withOffset(CGVector(dx: dx, dy: dy)).press(forDuration: 1)
            }
        }
        capture("languages")
        let system = XCUIApplication(bundleIdentifier: "com.apple.springboard")
        let choice = ".*(Pinyin|拼音|Chinese.*Simplified|中文.*简体).*"
        let inside = named(app, choice)
        let chinese = try find(inside.exists ? inside : named(system, choice), "choose-pinyin")
        XCTAssertTrue(chinese.isHittable)
        chinese.tap()
        for letter in "nihao" {
            let key = keyboard.keys.matching(NSPredicate(format: "label ==[c] %@", String(letter))).firstMatch
            try find(key, "letter-" + String(letter)).tap()
        }
        capture("typed")
        let first = named(app, "你好")
        let suggestion = try find(first.waitForExistence(timeout: 2) ? first : named(system, "你好"), "candidate")
        XCTAssertTrue(suggestion.isHittable)
        XCTAssertFalse(send.isEnabled)
        capture("candidate")
        suggestion.tap()
        XCTAssertEqual(input.value as? String, "你好")
        XCTAssertTrue(send.isEnabled)
        XCTAssertLessThanOrEqual(input.frame.maxY, keyboard.frame.minY + 2)
        XCTAssertLessThanOrEqual(list.frame.maxY, input.frame.minY + 2)
        capture("chosen")
        send.tap()
        let sent = try find(message(app, "你好"), "sent-pinyin")
        XCTAssertTrue(sent.isHittable)
        XCTAssertLessThanOrEqual(sent.frame.maxY, input.frame.minY + 2)
        capture("sent")
    }

    @MainActor
    private func action(_ app: XCUIApplication, _ pattern: String, _ stage: String) throws -> XCUIElement {
        let buttons = app.buttons.matching(NSPredicate(format: "label MATCHES[c] %@", pattern))
        let first = buttons.firstMatch
        if first.wait(for: \.isHittable, toEqual: true, timeout: 12) { return first }
        // 只操作最上层系统面板中可点击的按钮。
        if let visible = buttons.allElementsBoundByIndex.first(where: { $0.isHittable }) { return visible }
        capture(stage + "-blocked")
        XCTFail("No hittable system button for " + stage)
        throw Failure.missing
    }

    @MainActor
    func testCancelExport() throws {
        let app = try screen()
        try find(app.buttons["thread.robin"].firstMatch, "export-chat").tap()
        let file = try find(message(app, "kit.bin"), "export-message")
        file.coordinate(withNormalizedOffset: CGVector(dx: 0.24, dy: 0.5)).tap()
        let proceed = try find(app.buttons["export.proceed"].firstMatch, "export-button")
        let warning = try find(named(app, ".*不再受 CipherChat.*"), "export-privacy")
        XCTAssertTrue(warning.isHittable && proceed.isHittable)
        capture("warning")
        try find(app.buttons["export.cancel"].firstMatch, "export-cancel").tap()
        XCTAssertTrue(proceed.waitForNonExistence(timeout: 8))
        XCTAssertTrue(file.wait(for: \.isHittable, toEqual: true, timeout: 8))
        capture("dismissed")
        file.tap()
        try find(proceed, "export-repeat")
        XCTAssertTrue(warning.isHittable && proceed.isHittable)
        capture("reopened")
    }

    @MainActor
    func testSaveDocument() throws {
        let app = try screen()
        let file = message(app, "kit.bin")
        try find(app.buttons["export.proceed"].firstMatch, "export-continue").tap()
        let save = try action(app, "Save|存储|保存", "export-location")
        XCTAssertTrue(save.wait(for: \.isEnabled, toEqual: true, timeout: 6))
        capture("location")
        save.tap()
        XCTAssertTrue(save.waitForNonExistence(timeout: 8))
        try find(file, "export-file")
        XCTAssertTrue(file.wait(for: \.isHittable, toEqual: true, timeout: 8))
        capture("saved")
    }

    @MainActor
    func testImportDocument() throws {
        let app = try screen()
        try find(app.buttons["chat.attach"].firstMatch, "import-attach").tap()
        try find(app.buttons["文件"].firstMatch, "import-open").tap()
        _ = try action(app, "Cancel|取消|Close|关闭|Dismiss", "import-navigator")
        let file = app.descendants(matching: .any).matching(NSPredicate(
            format: "label MATCHES[c] %@ AND NOT (identifier BEGINSWITH %@)", "kit([.]bin)?([,， ].*)?", "message."
        ))
        func entry() -> XCUIElement? {
            guard file.firstMatch.waitForExistence(timeout: 3) else { return nil }
            return file.allElementsBoundByIndex.first { $0.isHittable }
        }
        var item = entry()
        if item == nil {
            capture("recent")
            try action(app, "Browse|浏览", "browse-tab").tap()
            item = entry()
            if item == nil {
                let local = named(app, "On My iPhone|我的 iPhone")
                if local.exists && local.isHittable { local.tap(); item = entry() }
            }
        }
        guard let item else {
            capture("file-missing")
            XCTFail("Saved sample not available in the Files browser")
            throw Failure.missing
        }
        capture("available")
        item.tap()
        let send = app.buttons["attachments.send"].firstMatch
        if !send.waitForExistence(timeout: 2) {
            let open = try action(app, "(Open|Done|打开|完成)( [（(]?[0-9]+[）)]?)?", "open-document")
            XCTAssertTrue(open.isEnabled)
            open.tap()
        }
        try find(send, "import-send")
        let name = try find(app.staticTexts["kit.bin"].firstMatch, "import-name")
        let recipient = try find(app.staticTexts["attachments.recipient"].firstMatch, "import-recipient")
        XCTAssertTrue(send.isEnabled && name.isHittable && recipient.label.contains("江野"))
        capture("review")
    }

    @MainActor
    func testDiscardDocument() throws {
        let app = try screen()
        let send = try find(app.buttons["attachments.send"].firstMatch, "import-review")
        try find(app.buttons["取消"].firstMatch, "import-cancel").tap()
        XCTAssertTrue(send.waitForNonExistence(timeout: 8))
        try find(message(app, "kit.bin"), "original-document")
        capture("back")
    }

    @MainActor
    func testFileSheet() throws {
        let app = try screen()
        try find(app.buttons["thread.robin"].firstMatch, "file-peer").tap()
        try find(app.buttons["chat.attach"].firstMatch, "file-plus").tap()
        try find(app.buttons["照片"].firstMatch, "photo-menu")
        let file = try find(app.buttons["文件"].firstMatch, "file-menu")
        capture("menu")
        file.tap()
        let recent = try find(named(app, "Recents|最近项目|Browse|浏览"), "file-browser")
        let cancel = try action(app, "Cancel|取消|Close|关闭|Dismiss", "file-cancel")
        XCTAssertTrue(cancel.isHittable)
        capture("browser")
        cancel.tap()
        XCTAssertTrue(recent.waitForNonExistence(timeout: 6))
        XCTAssertTrue(cancel.waitForNonExistence(timeout: 6))
        XCTAssertFalse(app.buttons["attachments.send"].firstMatch.exists)
        try find(app.buttons["chat.attach"].firstMatch, "after-cancel")
    }

    @MainActor
    private func firstTile(_ app: XCUIApplication) throws -> CGRect? {
        // 从一次完整快照定位系统网格，避开载入提示和不可点击的照片说明图标。
        let root = try app.snapshot()
        let width = root.frame.width
        var tiles = [CGRect]()
        var pending = root.children
        while let node = pending.popLast() {
            let frame = node.frame
            if frame.width > width * 0.26 && frame.width < width * 0.37 &&
                abs(frame.width - frame.height) < 5 && frame.minY > 54 && root.frame.insetBy(dx: -1, dy: -1).contains(frame) {
                tiles.append(frame)
            }
            pending.append(contentsOf: node.children)
        }
        for first in tiles.sorted(by: { $0.minY < $1.minY }) where first.midX < width / 4 {
            let row = tiles.filter { abs($0.midY - first.midY) < 4 && abs($0.width - first.width) < 4 }
            if row.contains(where: { abs($0.midX - width / 2) < 10 }) &&
                row.contains(where: { $0.midX > width * 0.75 }) { return first }
        }
        return nil
    }

    @MainActor
    private func firstPhoto(_ app: XCUIApplication) throws {
        let cancel = try action(app, "Cancel|取消|Close|关闭|Dismiss", "photo-opened")
        // 在原有时限内等系统图库出现，避免连续拉取整棵辅助功能树。
        let limit = ProcessInfo.processInfo.systemUptime + 12
        var visible = try firstTile(app)
        if visible == nil {
            let loaded = app.descendants(matching: .any).matching(NSPredicate(
                format: "identifier BEGINSWITH %@ OR label MATCHES[c] %@", "PXG",
                "Photos|Collections|图库|照片|精选集|相簿")).firstMatch
            _ = loaded.waitForExistence(timeout: max(0, limit - ProcessInfo.processInfo.systemUptime))
            visible = try firstTile(app)
        }
        if visible == nil && ProcessInfo.processInfo.systemUptime < limit {
            let images = app.images.matching(NSPredicate(format: "identifier BEGINSWITH %@", "PXG"))
            _ = images.firstMatch.waitForExistence(timeout: max(0, limit - ProcessInfo.processInfo.systemUptime))
            visible = try firstTile(app)
        }
        capture("grid")
        guard let rect = visible else {
            let root = try app.snapshot()
            var pending = root.children
            var count = 0
            while let node = pending.popLast(), count < 24 {
                if node.elementType == .image || node.elementType == .cell {
                    print("Picker geometry", node.elementType.rawValue, node.frame)
                    count += 1
                }
                pending.append(contentsOf: node.children)
            }
            capture("missing-tile")
            XCTFail("No three-column photo row in the picker")
            throw Failure.missing
        }
        XCTAssertTrue(cancel.isHittable)
        XCTAssertGreaterThan(rect.width, 54)
        XCTAssertLessThan(abs(rect.height - rect.width), 5)
        XCTAssertLessThan(rect.width, app.frame.width / 2)
        XCTAssertLessThan(rect.midX, app.frame.width / 2)
        let point = app.coordinate(withNormalizedOffset: .zero)
            .withOffset(CGVector(dx: rect.midX - app.frame.minX, dy: rect.midY - app.frame.minY))
        point.tap()
    }

    @MainActor
    private func openCard(_ app: XCUIApplication, _ username: String) throws {
        let row = try find(app.buttons["thread." + username].firstMatch, "card-peer")
        XCTAssertTrue(row.wait(for: \.isHittable, toEqual: true, timeout: 6))
        row.coordinate(withNormalizedOffset: CGVector(dx: 0.24, dy: 0.36)).tap()
        let title = try find(app.buttons["room.title"].firstMatch, "card-opened")
        XCTAssertTrue(title.label.contains(username == "leaf" ? "叶青" : "江野"))
        try find(app.buttons["核对安全号码后可发送文件"].firstMatch, "before-check")
        let attach = try find(app.buttons["chat.attach"].firstMatch, "before-attach")
        XCTAssertFalse(attach.isEnabled)
        try find(app.buttons["room.title"].firstMatch, "contact-title").tap()
        try find(app.buttons["安全号码与二维码"].firstMatch, "show-card").tap()
        try find(app.descendants(matching: .any).matching(identifier: "safety.qr").firstMatch, "own-card")
        try find(app.buttons["从照片核验二维码"].firstMatch, "check-action")
    }

    @MainActor
    private func scanCard(_ app: XCUIApplication, matched: Bool) throws {
        try find(app.buttons["从照片核验二维码"].firstMatch, "open-prompt").tap()
        try find(app.buttons["选择图片并核验"].firstMatch, "trusted-source").tap()
        try firstPhoto(app)
        let result = try find(app.staticTexts["safety.result"].firstMatch, "comparison")
        XCTAssertEqual(result.label, matched ? "二维码与当前身份一致" : "二维码核验失败")
        if !result.isHittable { app.swipeUp() }
        XCTAssertTrue(result.isHittable)
        XCTAssertFalse(app.buttons["安全号码完全一致"].firstMatch.exists)
        if !matched {
            XCTAssertFalse(named(app, "身份已核验").exists)
            try find(app.buttons["改为手动核对数字"].firstMatch, "manual-review")
        } else {
            try find(named(app, "身份已核验"), "contact-verified")
        }
        capture(matched ? "verified" : "rejected")
        try find(app.buttons["完成"].firstMatch, "card-close").tap()
        XCTAssertTrue(result.waitForNonExistence(timeout: 8))
        let attach = try find(app.buttons["chat.attach"].firstMatch, "after-attach")
        XCTAssertEqual(attach.isEnabled, matched)
    }

    @MainActor
    func testCardPrompt() throws {
        let app = try screen()
        try openCard(app, "leaf")
        try find(app.buttons["从照片核验二维码"].firstMatch, "photo-button").tap()
        let pick = try find(app.buttons["选择图片并核验"].firstMatch, "first-confirmation")
        try find(named(app, "二维码来自独立可信渠道吗？"), "source-question")
        capture("prompt")
        try find(app.buttons["取消"].firstMatch, "cancel-prompt").tap()
        XCTAssertTrue(pick.waitForNonExistence(timeout: 6))
        XCTAssertFalse(app.staticTexts["safety.result"].firstMatch.exists)
        XCTAssertFalse(named(app, "身份已核验").exists)
        try find(app.buttons["从照片核验二维码"].firstMatch, "stayed-on-card")
        capture("cancelled")
    }

    @MainActor
    func testForeignCard() throws {
        let app = try screen()
        try scanCard(app, matched: false)
        let edge = app.coordinate(withNormalizedOffset: CGVector(dx: 0.005, dy: 0.52))
        edge.press(forDuration: 0.05, thenDragTo: app.coordinate(withNormalizedOffset: CGVector(dx: 0.88, dy: 0.52)))
        try find(app.buttons["thread.robin"].firstMatch, "back-list")
    }

    @MainActor
    func testMatchingCard() throws {
        let app = try screen()
        try openCard(app, "robin")
        XCTAssertFalse(app.staticTexts["safety.result"].firstMatch.exists)
        try scanCard(app, matched: true)
        XCTAssertFalse(app.buttons["核对安全号码后可发送文件"].firstMatch.exists)
        capture("ready")
    }

    @MainActor
    func testPhotoSheet() throws {
        let app = try screen()
        try find(app.buttons["chat.attach"].firstMatch, "photo-plus").tap()
        try find(app.buttons["照片"].firstMatch, "open-photos").tap()
        try firstPhoto(app)
        capture("selected")
        let choose = try action(app, "(Add|添加|完成|Done|Select|选择)( [（(]?1[）)]?( Photo| Item| 张照片)?)?", "photo-choose")
        XCTAssertTrue(choose.isEnabled && choose.isHittable)
        choose.tap()
        let target = try find(app.staticTexts["attachments.recipient"].firstMatch, "review-recipient")
        XCTAssertTrue(target.label.contains("江野"))
        let confirm = try find(app.buttons["attachments.send"].firstMatch, "photo-confirmation")
        XCTAssertTrue(confirm.isEnabled)
        capture("review")
    }

    @MainActor
    func testConfirmPhoto() throws {
        let app = try screen()
        let send = try find(app.buttons["attachments.send"].firstMatch, "photo-send")
        XCTAssertTrue(send.isEnabled)
        send.tap()
        XCTAssertTrue(send.waitForNonExistence(timeout: 8))
        try find(app.buttons["chat.attach"].firstMatch, "photo-return")
    }

    @MainActor
    func testBatch() throws {
        let app = try screen()
        let send = try find(app.buttons["attachments.send"].firstMatch, "review")
        try find(app.staticTexts["trail.txt"].firstMatch, "review-document")
        try find(app.staticTexts["lake.png"].firstMatch, "review-photo")
        XCTAssertTrue(send.isEnabled)
        capture("review")
        send.tap()
        XCTAssertTrue(send.waitForNonExistence(timeout: 8))
        try find(message(app, "lake.png"), "uploaded-photo")
        try find(message(app, "trail.txt"), "uploaded-document")
        capture("batch")
    }
}
