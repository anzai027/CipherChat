#if targetEnvironment(simulator)
import UIKit

// 只记耗时、行数和位移，不记录消息、账号或会话标识。
@MainActor
final class Probe: NSObject {
    static let enabled = ProcessInfo.processInfo.environment["CIPHERCHAT_CASE"] == "tablet-speed-upgrade"
    private static let queue = DispatchQueue(label: "CipherChat.UI.Measure")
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
        guard enabled else { return }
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
        hits = 0
        misses = 0
    }

    static func data(_ id: String) {
        guard enabled, received == nil, let item = pending, id.hasPrefix(item.0 + "/") else { return }
        received = CACurrentMediaTime()
    }

    static func measured(hit: Bool) {
        guard enabled, pending != nil else { return }
        if hit { hits += 1 } else { misses += 1 }
    }

    static func ready(_ key: String, count: Int) {
        guard enabled, let item = pending, key.hasPrefix(item.0 + "/") else { return }
        pending = nil
        let now = CACurrentMediaTime()
        let model = received ?? now
        record("layout", ["ms": 1000 * (now - item.1), "rows": Double(count),
                          "model": 1000 * (model - item.1), "visible": 1000 * (now - model),
                          "recorded": received == nil ? 0 : 1, "hits": Double(hits), "misses": Double(misses)])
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
