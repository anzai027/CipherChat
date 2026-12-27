import SwiftUI
import Observation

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
    var friends = [Fields]()
    var contact = Fields()
    var group = Fields()
    var match = Fields()
    var blocks = [Fields]()
    var candidates = [String]()
    var created = ""
    var security = Fields()
    var details = Fields()
    var targets = [Fields]()
    var hits = [Fields]()
    var digits = ""
    var qr = ""
    var compared = ""
    var ticket = ""
    var sent = ""
    var destination = ""
    var focusID = ""
    var preview: Picture?
    let geometry = Geometry()
    var feed = Transcript()
    var online: Bool { chat.str("state") == "online" }
    var archived: Bool {
        !key.isEmpty && !key.hasPrefix("g/") && chat.flag("contactsReady") && contact.str("username").isEmpty
    }
    var writable: Bool {
        online && (key.hasPrefix("g/") ? group.flag("canSend") :
            chat.flag("contactsReady") && !archived && ["verified", "unverified"].contains(chat.str("trust")))
    }
    var title: String {
        let text = chat.str("title")
        return text.isEmpty || text == chat.str("peer") ? (archived ? "旧会话" : "正在同步…") : text
    }
    var photos = Fields()
    var requests = [Fields]()
    var key = ""
    var epoch = -1
    var alert = ""
    var probe = ""
    var prints = ""
    var saved = false
    var active = false
    var shielding = false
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
        if scene == .background {
            // 同步收起敏感页面，等业务线程确认锁定后才替换为解锁界面。
            if gate.flag("enabled") && !gate.flag("locked") {
                shielding = true
                preview = nil
            }
            purge()
        }
        send("focus", [active, scene == .background])
    }

    func purge() {
        geometry.clear()
        Pictures.shared.clear()
    }

    func touch() {
        if Date().timeIntervalSince(last) > 1 {
            last = Date()
            send("touch")
        }
    }

    func notify(_ text: String) {
        guard active && !shielding && !gate.flag("locked") else { return }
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
            purge()
            preview = nil
            created = ""
            focusID = ""
            ticket = ""
            sent = ""
            destination = ""
            alert = ""
            prints = ""
            probe = ""
        }
        if let value = data["epoch"] as? Int { epoch = value }
        if let value = data["guard"] as? Fields {
            gate = value
            if gate.flag("locked") || !gate.flag("enabled") { shielding = false }
        }
        if let value = data["signedIn"] as? Bool { signed = value }
        if reset || data["device"] != nil { device = data.row("device") }
        if reset || data["chat"] != nil { chat = data.row("chat") }
        if reset || data["contact"] != nil { contact = data.row("contact") }
        if reset || data["group"] != nil { group = data.row("group") }
        if reset || data["groupFriends"] != nil { friends = data.rows("groupFriends") }
        if reset || data["blocks"] != nil { blocks = data.rows("blocks") }
        if reset || data["match"] != nil { match = data.row("match") }
        if reset || data["candidates"] != nil { candidates = data["candidates"] as? [String] ?? [] }
        if reset || data["security"] != nil { security = data.row("security") }
        if reset || data["messageInfo"] != nil { details = data.row("messageInfo") }
        if reset || data["targetDetails"] != nil { targets = data.rows("targetDetails") }
        if reset || data["matches"] != nil { hits = data.rows("matches") }
        if reset || digits != chat.str("number") {
            qr = ""
            compared = ""
            digits = chat.str("number")
        }
        if reset || data["profile"] != nil { profile = data.row("profile") }
        if reset || data["key"] != nil { key = data.str("key") }
        if reset || data["inbox"] != nil { inbox = data.rows("inbox").map(ThreadItem.init) }
        if reset || data["people"] != nil { people = data.rows("people") }
        if reset || data["photos"] != nil { photos = data.row("photos") }
        if reset || data["requests"] != nil { requests = data.rows("requests") }
        if reset || data["patch"] != nil {
            if !feed.apply(data.row("patch"), key: key, reset: reset) { send("refresh") }
#if targetEnvironment(simulator)
            if let row = feed.rows.first { Probe.data(row.id) }
#endif
        }
        for event in data.rows("events") {
            let args = event["args"] as? [Any] ?? []
            let text = args.first as? String ?? ""
            switch event.str("type") {
            case "toast", "banner": notify(text)
            case "tested":
                probe = args.first as? Bool == true ? "连接成功，已核对服务器身份" : (args.last as? String ?? "未能连接")
            case "prints": prints = args.last as? String ?? ""
            case "saved": saved = true
            case "room": created = text
            case "sent":
                if args.count == 3, args[1] as? Bool == true, let target = args[2] as? String {
                    destination = target
                    sent = text
                }
                ticket = text
            case "qr", "compared":
                guard args.count == 3, text == chat.str("peer"), args[1] as? String == digits, !digits.isEmpty else { continue }
                if event.str("type") == "qr" { qr = args[2] as? String ?? "" }
                else { compared = args[2] as? Bool == true ? "二维码与当前身份一致" : "核验失败，请核实双方身份" }
            case "located":
                if args.count == 6, let id = args[1] as? String, let author = args[2] as? String,
                   args[5] as? String == key { focusID = key + "/" + author + "/" + id }
            case "preview":
                if args.count == 4, let name = args[1] as? String, let previous = args[2] as? Bool, let next = args[3] as? Bool {
                    preview = Picture(path: text, name: name, previous: previous, next: next)
                }
            default: break
            }
        }
        ready = true
    }
}
