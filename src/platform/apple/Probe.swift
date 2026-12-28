#if targetEnvironment(simulator)
import UIKit
import SwiftUI

// 只在指定模拟器上提供拖动起点，接收端使用应用原有的系统拖放入口。
struct SampleDocument: View {
    var body: some View {
        Label("trail.txt", systemImage: "doc.text")
            .font(.headline)
            .padding()
            .frame(maxWidth: .infinity, alignment: .leading)
            .background(.thinMaterial, in: RoundedRectangle(cornerRadius: 16))
            .contentShape(Rectangle())
            .onDrag {
                let path = URL.documentsDirectory.appending(path: "Checks/trail.txt")
                guard let item = NSItemProvider(contentsOf: path) else { return NSItemProvider() }
                item.suggestedName = "trail.txt"
                return item
            }
            .accessibilityElement(children: .ignore)
            .accessibilityLabel("trail.txt")
            .accessibilityIdentifier("drop.trail")
            .padding()
    }
}

// 只记耗时、行数和位移，不记录消息、账号或会话标识。
@MainActor
final class Probe: NSObject {
    static let enabled = ["tablet-speed-upgrade", "tablet-controls-upgrade"].contains(
        ProcessInfo.processInfo.environment["CIPHERCHAT_CASE"] ?? "")
    private static let queue = DispatchQueue(label: "CipherChat.UI.Measure")
    private static let pinyin = ProcessInfo.processInfo.environment["CIPHERCHAT_CASE"] == "phone-pinyin"
    private static var recorded = false
    static func composing(_ view: UITextView) {
        guard pinyin, !recorded, view.markedTextRange != nil,
              view.textInputMode?.primaryLanguage?.lowercased().hasPrefix("zh") == true else { return }
        recorded = true
        let path = URL.documentsDirectory.appending(path: "Checks/pinyin")
        queue.async { try? Data("marked".utf8).write(to: path, options: .atomic) }
    }
    private static let checking = ProcessInfo.processInfo.environment["CIPHERCHAT_CASE"] == "phone-resume-upgrade"
    private static var checked = false
    static func contrast(_ info: UILabel) {
        guard checking, !checked, UIAccessibility.shouldDifferentiateWithoutColor,
              info.text?.hasPrefix("已读 · ") == true else { return }
        DispatchQueue.main.async { [weak info] in
            guard !checked, let info, let window = info.window, info.traitCollection.accessibilityContrast == .high,
                  info.text?.hasPrefix("已读 · ") == true, !info.isHidden,
                  info.convert(info.bounds, to: window).intersects(window.bounds) else { return }
            checked = true
            let path = URL.documentsDirectory.appending(path: "Checks/contrast")
            queue.async { try? Data("visible".utf8).write(to: path, options: .atomic) }
        }
    }

    private static var reference: String?
    static func located(_ line: Line) {
        guard ProcessInfo.processInfo.environment["CIPHERCHAT_CASE"] == "phone" else { return }
        if line.own && !line.reply.isEmpty { reference = line.reply; return }
        guard !line.own, line.message == reference else { return }
        reference = nil
        let path = URL.documentsDirectory.appending(path: "Checks/reference")
        queue.async { try? Data("visible".utf8).write(to: path, options: .atomic) }
    }

    private static var pending: (String, CFTimeInterval)?
    private static var received: CFTimeInterval?
    private static var rendering: CFTimeInterval?
    private static var applying: CFTimeInterval?
    private static var displayed: CFTimeInterval?
    private static var reused = false
    private static var spans = [String: Double]()
    private static var made = 0
    private static var updates = 0
    private static var hits = 0
    private static var misses = 0
    private var display: CADisplayLink?
    private var prior: CFTimeInterval = 0
    private var clock: CFTimeInterval = 0
    private var delayed = 0
    private var longest: CFTimeInterval = 0
    private var seconds: CFTimeInterval = 0
    private var worst: CFTimeInterval = 0
    private var late = 0
    private var samples = 0

    static func record(_ event: String, _ fields: [String: Double]) {
        guard enabled, fields["event"] == nil else { return }
        let path = URL.documentsDirectory.appending(path: "Checks/metrics.jsonl")
        queue.async {
            var data: [String: Any] = fields
            data["event"] = event
            guard var bytes = try? JSONSerialization.data(withJSONObject: data) else { return }
            bytes.append(10)
            if !FileManager.default.fileExists(atPath: path.path) {
                try? bytes.write(to: path, options: .withoutOverwriting)
                return
            }
            guard let output = try? FileHandle(forWritingTo: path) else { return }
            defer { try? output.close() }
            do {
                try output.seekToEnd()
                try output.write(contentsOf: bytes)
            } catch { return }
        }
    }

    static func opening(_ key: String) {
        guard enabled else { return }
        pending = (key, CACurrentMediaTime())
        received = nil
        rendering = nil
        applying = nil
        displayed = nil
        reused = false
        spans.removeAll(keepingCapacity: true)
        made = 0
        updates = 0
        hits = 0
        misses = 0
    }

    static func data(_ id: String, clock: Any?, arrived: CFTimeInterval) {
        guard enabled, received == nil, let item = pending, id.hasPrefix(item.0 + "/") else { return }
        let end = CACurrentMediaTime()
        received = end
        guard let values = clock as? [Double], values.count == 5 else { return }
        let marks = [item.1] + values + [arrived, end]
        guard marks == marks.sorted() else { return }
        let parts = ["encode", "worker", "select", "publish", "decode", "main", "apply"]
        for (i, name) in parts.enumerated() {
            spans[name] = 1000 * (marks[i + 1] - marks[i])
        }
    }

    static func render(_ id: String?) {
        guard enabled, received != nil, rendering == nil, let item = pending,
              let id, id.hasPrefix(item.0 + "/") else { return }
        rendering = CACurrentMediaTime()
    }

    static func submitted(_ id: String?) {
        guard enabled, rendering != nil, applying == nil, let item = pending,
              let id, id.hasPrefix(item.0 + "/") else { return }
        applying = CACurrentMediaTime()
    }

    static func complete(_ id: String?) {
        guard enabled, applying != nil, displayed == nil, let item = pending,
              let id, id.hasPrefix(item.0 + "/") else { return }
        displayed = CACurrentMediaTime()
    }

    static func binding(reusing value: Bool) {
        guard enabled, pending != nil else { return }
        reused = value
    }

    static func elapsed(_ stage: String, since start: CFTimeInterval) {
        guard enabled, pending != nil, applying != nil else { return }
        spans[stage, default: 0] += 1000 * (CACurrentMediaTime() - start)
    }

    static func cell(created: Bool) {
        guard enabled, applying != nil, pending != nil else { return }
        if created { made += 1 } else { updates += 1 }
    }

    static func measured(hit: Bool) {
        guard enabled, pending != nil else { return }
        if hit { hits += 1 } else { misses += 1 }
    }

    static func ready(_ key: String, count: Int) {
        guard enabled, let item = pending, key.hasPrefix(item.0 + "/"),
              let model = received, let render = rendering, let submitted = applying, let complete = displayed else { return }
        pending = nil
        let now = CACurrentMediaTime()
        let phases: [String: Double] = [
            "ms": 1000 * (now - item.1), "rows": Double(count),
            "model": 1000 * (model - item.1), "visible": 1000 * (now - model),
            "view": 1000 * (render - model), "prepare": 1000 * (submitted - render),
            "snapshot": 1000 * (complete - submitted), "present": 1000 * (now - complete),
            "updates": Double(updates), "created": Double(made), "recorded": 1,
            "hits": Double(hits), "misses": Double(misses), "reused": reused ? 1 : 0
        ]
        record("layout", phases.merging(spans) { prior, _ in prior })
    }

    func begin() {
        guard Self.enabled else { return }
        end()
        prior = 0
        clock = 0
        delayed = 0
        longest = 0
        samples = 0
        late = 0
        seconds = 0
        worst = 0
        let link = CADisplayLink(target: self, selector: #selector(tick(_:)))
        link.add(to: .main, forMode: .common)
        display = link
    }

    @objc private func tick(_ link: CADisplayLink) {
        let now = CACurrentMediaTime()
        defer { prior = link.timestamp; clock = now }
        let delta = link.timestamp - prior
        let period = link.targetTimestamp - link.timestamp
        guard prior > 0, delta > 0, period > 0 else { return }
        let actual = now - clock
        if clock > 0 && actual > 1.5 * period { delayed += 1 }
        if clock > 0 { longest = max(longest, actual) }
        samples += 1
        if delta > 1.5 * period { late += 1 }
        seconds += delta
        worst = max(worst, delta)
    }

    func end() {
        guard let display else { return }
        display.invalidate()
        self.display = nil
        if samples > 0 {
            Self.record("drag", ["samples": Double(samples), "late": Double(late),
                                "elapsed": seconds * 1000, "max": worst * 1000,
                                "slowCallbacks": Double(delayed), "longestCallback": longest * 1000])
        }
    }
}
#endif
