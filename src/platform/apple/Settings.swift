import SwiftUI

struct Settings: View {
    @Environment(Client.self) private var client
    @Environment(Route.self) private var route
    @State private var logout = false
    var body: some View {
        Form {
            Section {
                Button { route.sheet = .profile } label: {
                    HStack(spacing: 14) {
                        Avatar(key: "p/" + client.profile.str("account"), name: client.profile.str("name"),
                               glyph: client.profile.str("avatar"), size: 62)
                        VStack(alignment: .leading, spacing: 4) {
                            Text(client.profile.str("name")).font(.headline)
                            Text("@" + client.profile.str("username")).foregroundStyle(.secondary).font(.subheadline)
                        }
                        Spacer()
                        Image(systemName: "chevron.right").font(.caption.bold()).foregroundStyle(.tertiary)
                    }.padding(.vertical, 6).contentShape(Rectangle())
                }.buttonStyle(.plain).accessibilityIdentifier("settings.profile")
            }
            Section {
                Button("安全中心", systemImage: "checkmark.shield") { route.sheet = .security }
                Button("应用锁", systemImage: "lock") { route.sheet = .lock }
                    .accessibilityIdentifier("settings.lock")
                if client.gate.flag("enabled") {
                    Button("立即锁定", systemImage: "lock.fill") { client.send("lock") }
                }
            }
            Section("外观") {
                Picker("主题", selection: preference("theme")) {
                    Text("跟随系统").tag(0)
                    Text("浅色").tag(1)
                    Text("深色").tag(2)
                }
                Picker("聊天壁纸", selection: preference("wallpaper")) {
                    Text("纯色").tag(0)
                    Text("湖畔").tag(1)
                    Text("晨曦").tag(2)
                    Text("星夜").tag(3)
                }
                Toggle("减少动态效果", isOn: Binding(
                    get: { client.device.flag("reduced") }, set: { client.send("prefs", ["reduced", $0]) }
                ))
            }
            Section {
                Picker("应用内提醒", selection: Binding(
                    get: { client.device.int("level") }, set: { client.send("notification", [$0]) }
                )) {
                    Text("发件人和内容").tag(0)
                    Text("仅发件人").tag(1)
                    Text("仅提示新消息").tag(2)
                    Text("关闭").tag(3)
                }
            } footer: {
                Text("个人签名版仅在应用内提醒。系统暂停应用时，新消息会在重新连接后收取。")
            }
            Section {
                Installation()
                LabeledContent("服务器", value: client.device.str("host"))
                Button("退出登录", role: .destructive) { logout = true }
                    .accessibilityIdentifier("settings.signout")
            } footer: { Text("退出登录后可以更改连接设置。") }
        }
        .navigationTitle("设置")
        .confirmationDialog("退出当前账号？", isPresented: $logout, titleVisibility: .visible) {
            Button("退出登录", role: .destructive) { client.send("logout") }
                .accessibilityIdentifier("settings.confirm")
        } message: { Text("本机加密历史会保留。未发送的草稿会清除。") }
        .record("settings")
    }
    private func preference(_ field: String) -> Binding<Int> {
        Binding(get: { client.device.int(field) }, set: { client.send("prefs", [field, $0]) })
    }
}

struct Profile: View {
    @Environment(\.scenePhase) private var scene
    @Environment(Client.self) private var client
    @State private var name = ""
    @State private var glyph = ""
    @State private var bio = ""
    @FocusState private var field: Int?
    @State private var submitted: [String]?
    @State private var previous = ""
    @State private var pass = ""
    @State private var confirm = ""
    private var key: String { "p/" + client.profile.str("account") }
    private var stored: [String] {
        ["name", "avatar", "bio"].map { client.profile.str($0) }
    }
    private var nickname: String { name.trimmingCharacters(in: .whitespacesAndNewlines) }
    private var changes: [String] { [nickname, glyph, bio] }
    private var warning: String {
        let issue = Nickname.issue(name)
        if !issue.isEmpty { return issue }
        if glyph.unicodeScalars.contains(where: { $0.properties.generalCategory == .control }) {
            return "头像符号不能有换行或控制字符。"
        }
        if glyph.utf8.count > 12 { return "头像符号最多 12 字节，请缩短后再试。" }
        if bio.utf8.count > 192 { return "个人简介最多 192 字节，请缩短后再试。" }
        if bio.unicodeScalars.contains(where: { $0.properties.generalCategory == .control }) {
            return "个人简介请写在一行内，去掉制表符等控制字符。"
        }
        return ""
    }
    var body: some View {
        Form {
            Section {
                HStack {
                    Avatar(key: key, name: name, glyph: glyph, size: 68)
                    Spacer()
                    Menu("更改头像") {
                        Button("从照片中选取") { client.send("pick", ["portrait", key]) }
                        if !client.photos.str(key).isEmpty {
                            Button("移除照片", role: .destructive) { client.send("resetPhoto", [key]) }
                        }
                    }
                }
                LabeledContent("用户名", value: "@" + client.profile.str("username"))
                VStack(alignment: .leading, spacing: 5) {
                    Text("昵称").font(.caption).foregroundStyle(.secondary)
                    TextField("昵称", text: $name, prompt: Text("必填，最多 24 个字"))
                        .accessibilityIdentifier("profile.name")
                        .focused($field, equals: 0).submitLabel(.next).onSubmit { field = 1 }
                }
                VStack(alignment: .leading, spacing: 5) {
                    Text("头像符号").font(.caption).foregroundStyle(.secondary)
                    TextField("头像符号", text: $glyph, prompt: Text("一个字或表情"))
                        .accessibilityIdentifier("profile.glyph")
                        .focused($field, equals: 1).submitLabel(.next).onSubmit { field = 2 }
                }
                VStack(alignment: .leading, spacing: 5) {
                    Text("个人简介").font(.caption).foregroundStyle(.secondary)
                    TextField("个人简介", text: $bio, prompt: Text("一句话介绍自己"), axis: .vertical)
                        .accessibilityIdentifier("profile.bio")
                        .focused($field, equals: 2).lineLimit(1...5)
                }
                if !warning.isEmpty { Text(warning).font(.footnote).foregroundStyle(.red) }
                Button("保存资料") {
                    field = nil
                    submitted = changes
                    client.send("edit", changes)
                }
                .accessibilityIdentifier("profile.save")
                .disabled(!client.online || changes == stored || !warning.isEmpty)
            } footer: { Text("照片只保存在本机。昵称、头像符号和简介会更新到账号资料。") }
            Section("修改登录密码") {
                SecureField("当前密码", text: $previous).textContentType(.password)
                SecureField("新密码（至少 12 字节）", text: $pass).textContentType(.newPassword)
                SecureField("确认新密码", text: $confirm).textContentType(.newPassword)
                if !confirm.isEmpty && !Password.same(pass, confirm) { Text("两次密码不一致").foregroundStyle(.red) }
                Button("修改密码") {
                    client.send("password", [previous, pass])
                    previous = ""; pass = ""; confirm = ""
                }.disabled(previous.isEmpty || !Password.same(pass, confirm) || !Password.fits(pass))
            }
        }
        .navigationTitle("个人资料")
        .autocorrectionDisabled()
        .scrollDismissesKeyboard(.immediately)
        .onChange(of: scene) { _, phase in
            if phase == .background { previous = ""; pass = ""; confirm = "" }
        }
        .onChange(of: key, initial: true) { _, _ in
            name = client.profile.str("name")
            glyph = client.profile.str("avatar")
            bio = client.profile.str("bio")
            submitted = nil
        }
        .onChange(of: stored) { _, updated in
            guard let submitted, submitted == updated else { return }
            self.submitted = nil
            client.notify("个人资料已更新")
        }
    }
}

struct LockSettings: View {
    @Environment(\.scenePhase) private var scene
    @Environment(Client.self) private var client
    @Environment(Route.self) private var route
    @State private var previous = ""
    @State private var pass = ""
    @State private var confirm = ""
    @State private var minutes = 5
    @State private var disable = false
    private var enabled: Bool { client.gate.flag("enabled") }
    var body: some View {
        Form {
            Section {
                if enabled { SecureField("当前应用锁口令", text: $previous) }
                SecureField(enabled ? "新口令" : "应用锁口令", text: $pass)
                    .accessibilityIdentifier("lock.input")
                SecureField("再次输入口令", text: $confirm)
                    .accessibilityIdentifier("lock.confirm")
                if pass.utf8.count > 256 {
                    Text("口令超过 256 字节，请缩短后再试。").foregroundStyle(.red)
                } else if !confirm.isEmpty && !Password.same(pass, confirm) {
                    Text("两次口令不一致").foregroundStyle(.red)
                }
                Picker("闲置自动锁定", selection: $minutes) {
                    ForEach([1, 5, 15, 30, 0], id: \.self) { n in
                        Text(n == 0 ? "仅进入后台时" : "\(n) 分钟").tag(n)
                    }
                }
                Button(enabled ? "更新口令和时间" : "启用应用锁") {
                    client.send("guard", [previous, pass, minutes, false])
                    pass = ""; confirm = ""; previous = ""
                }.disabled(!Password.same(pass, confirm) || !Password.lock(pass) || (enabled && previous.isEmpty))
                .accessibilityIdentifier("lock.submit")
            } footer: {
                Text("口令至少 8 个字符，最多 256 字节，独立于登录密码。更改口令后需重新启用生物识别。")
            }
            if enabled {
                Section {
                    if client.gate.flag("supported") || client.gate.flag("enrolled") {
                        Button(client.gate.flag("enrolled") ? "关闭生物识别" : "使用面容或触控 ID") {
                            client.send("biometrics", [previous, !client.gate.flag("enrolled")])
                            previous = ""
                        }.disabled(previous.isEmpty)
                    }
                    Button("关闭应用锁", role: .destructive) { disable = true }.disabled(previous.isEmpty)
                } footer: { Text("更改以上选项前，请输入当前应用锁口令。") }
            }
            if !client.gate.str("warning").isEmpty { Text(client.gate.str("warning")).foregroundStyle(.red) }
        }
        .onAppear { minutes = client.gate.int("minutes"); client.saved = false }
        .onChange(of: client.saved) { _, saved in if saved { route.sheet = nil } }
        .navigationTitle("应用锁")
        .onChange(of: scene) { _, phase in
            if phase == .background { previous = ""; pass = ""; confirm = ""; disable = false }
        }
        .confirmationDialog("关闭应用锁？", isPresented: $disable) {
            Button("关闭应用锁", role: .destructive) {
                client.send("guard", [previous, "", minutes, true]); previous = ""
            }
        }
    }
}

struct Security: View {
    @Environment(Client.self) private var client
    @Environment(Route.self) private var route
    var body: some View {
        let info = client.security
        Form {
            if info.isEmpty { ProgressView("正在检查") }
            else {
                Section("连接和本机资料") {
                    check("TLS 1.3 加密连接", info.flag("tls"))
                    check("服务器证书", info.flag("certificate"))
                    check("设备身份", info.flag("identity"))
                    check("加密历史", info.flag("archive"))
                }
                Section("预密钥") {
                    LabeledContent("服务器剩余数量", value: info.int("stock") < 0 ? "未知" : String(info.int("stock")))
                    if info.int("signedAt") > 0 {
                        let date = Date(timeIntervalSince1970: Double(info.int("signedAt")) / 1000)
                        LabeledContent("签名更新时间", value: date.formatted(date: .numeric, time: .shortened))
                    }
                    if info.flag("failed") { Text("补充失败，请检查连接").foregroundStyle(.red) }
                    else if info.flag("pending") { Text("等待服务器确认") }
                }
                let items = info.rows("checks")
                if !items.isEmpty {
                    Section("设备核验") {
                        ForEach(items.indices, id: \.self) { i in
                            let person = items[i]
                            Button {
                                route.show("p/" + person.str("account"), using: client)
                            } label: {
                                HStack {
                                    Person(data: person)
                                    Text(person.flag("changed") ? "身份变化" : person.flag("verified") ? "已核验" : "待核验")
                                        .font(.caption)
                                        .foregroundStyle(person.flag("changed") ? Color.red : .secondary)
                                }
                            }.buttonStyle(.plain)
                        }
                    }
                }
                Section("版本") {
                    LabeledContent("客户端", value: info.str("client"))
                    LabeledContent("服务器自报", value: info.str("server"))
                }
            }
        }
        .navigationTitle("安全中心")
        .onAppear { client.send("audit") }
        .refreshable { client.send("audit") }
    }
    private func check(_ name: String, _ ok: Bool) -> some View {
        LabeledContent(name) {
            Label(ok ? "正常" : "待检查", systemImage: ok ? "checkmark.circle.fill" : "exclamationmark.triangle")
                .foregroundStyle(ok ? Color.jade : .orange)
        }
    }
}
