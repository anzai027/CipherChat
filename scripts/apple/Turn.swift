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
        XCTAssertTrue(feed.apply(["tail": 2, "items": [item(0)]], key: "p/alice", reset: false))
        XCTAssertEqual(feed.rows.map(\.message), ["0", "1", "2"])
        XCTAssertTrue(feed.apply([:], key: "", reset: true))
        XCTAssertTrue(feed.rows.isEmpty)
    }

    @MainActor
    func testMarkedText() throws {
        let input = Writer()
        var draft = "", composing = false
        let editor = Editor(text: Binding(get: { draft }, set: { draft = $0 }), focus: .constant(false),
                            composing: Binding(get: { composing }, set: { composing = $0 }), submit: {})
        let observer = editor.makeCoordinator()
        input.delegate = observer
        input.setMarkedText("nihao", selectedRange: NSRange(location: 5, length: 0))
        XCTAssertNotNil(input.markedTextRange)
        observer.textViewDidChange(input)
        XCTAssertTrue(composing)
        XCTAssertTrue(draft.isEmpty)
        input.setMarkedText("你好", selectedRange: NSRange(location: 2, length: 0))
        input.unmarkText()
        observer.textViewDidChange(input)
        XCTAssertFalse(composing)
        XCTAssertEqual(draft, "你好")
        let text = String(repeating: "你好 🌐\n", count: 210)
        input.text = text
        observer.textViewDidChange(input)
        XCTAssertEqual(draft, text)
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
    private func find(_ element: XCUIElement, _ name: String) throws -> XCUIElement {
        guard element.waitForExistence(timeout: 12) else {
            capture(name + "-failure")
            XCTFail("Missing " + name)
            throw Failure.missing
        }
        return element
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
        let received = app.descendants(matching: .any).matching(identifier: "message.received").firstMatch
        try find(received, "received")
        received.coordinate(withNormalizedOffset: CGVector(dx: 0.28, dy: 0.65)).press(forDuration: 0.9)
        let reply = try find(app.buttons["回复"].firstMatch, "reply")
        capture("context")
        reply.tap()
        try find(app.buttons["取消回复"].firstMatch, "citation")
        input.tap()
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
}
