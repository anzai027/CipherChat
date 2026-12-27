import SwiftUI
import Observation

typealias Fields = [String: Any]
extension Dictionary where Key == String, Value == Any {
    func str(_ name: String) -> String { self[name] as? String ?? "" }
    func flag(_ name: String) -> Bool { self[name] as? Bool ?? false }
    func int(_ name: String) -> Int { self[name] as? Int ?? 0 }
    func row(_ name: String) -> Fields { self[name] as? Fields ?? [:] }
    func rows(_ name: String) -> [Fields] { self[name] as? [Fields] ?? [] }
}

struct ThreadItem: Identifiable {
    let id: String
    let row: Fields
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
}

@MainActor @Observable
final class Client {
    var ready = false
    var signed = false
    var failure = ""
    var gate = Fields()
    var device = Fields()
    var chat = Fields()
    var profile = Fields()
    var inbox = [ThreadItem]()
    var people = [Fields]()
    var photos = Fields()
    var requests = [Fields]()
    var key = ""
    var epoch = -1
    var alert = ""
    var probe = ""
    var prints = ""
    var saved = false
    var active = false
    @ObservationIgnored private var started = false
    @ObservationIgnored private var timer: Task<Void, Never>?
    @ObservationIgnored private var last = Date.distantPast

    func connect() {
        guard !started else { return }
        started = true
        CCCore.start { [weak self] data in
            MainActor.assumeIsolated { self?.receive(data) }
        }
    }

    func send(_ name: String, _ args: [Any] = []) {
        CCCore.send(["v": 1, "epoch": epoch, "key": key, "cmd": name, "args": args])
    }

    func focus(_ scene: ScenePhase) {
        active = scene == .active
        if !active { alert = "" }
        send("focus", [active, scene == .background])
    }

    func touch() {
        if Date().timeIntervalSince(last) > 1 {
            last = Date()
            send("touch")
        }
    }

    func notify(_ text: String) {
        guard active && !gate.flag("locked") else { return }
        timer?.cancel()
        alert = text
        timer = Task { [weak self] in
            try? await Task.sleep(for: .seconds(3))
            if !Task.isCancelled { self?.alert = "" }
        }
    }

    func receive(_ data: Fields) {
        if let value = data["failure"] as? String { failure = value }
        guard data.int("v") == 1 else { return }
        let reset = data.flag("reset")
        if reset {
            alert = ""
            prints = ""
            probe = ""
        }
        if let value = data["epoch"] as? Int { epoch = value }
        if let value = data["guard"] as? Fields { gate = value }
        if let value = data["signedIn"] as? Bool { signed = value }
        if reset || data["device"] != nil { device = data.row("device") }
        if reset || data["chat"] != nil { chat = data.row("chat") }
        if reset || data["profile"] != nil { profile = data.row("profile") }
        if reset || data["key"] != nil { key = data.str("key") }
        if reset || data["inbox"] != nil { inbox = data.rows("inbox").map(ThreadItem.init) }
        if reset || data["people"] != nil { people = data.rows("people") }
        if reset || data["photos"] != nil { photos = data.row("photos") }
        if reset || data["requests"] != nil { requests = data.rows("requests") }
        for event in data.rows("events") {
            let args = event["args"] as? [Any] ?? []
            let text = args.first as? String ?? ""
            switch event.str("type") {
            case "toast", "banner": notify(text)
            case "tested":
                probe = args.first as? Bool == true ? "连接成功，已核对服务器身份" : (args.last as? String ?? "未能连接")
            case "prints": prints = args.last as? String ?? ""
            case "saved": saved = true
            default: break
            }
        }
        ready = true
    }
}
