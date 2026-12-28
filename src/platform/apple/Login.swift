import SwiftUI

struct Submit: View {
    let title: String
    var busy = false
    var disabled = false
    let action: () -> Void
    var body: some View {
        Button(action: action) {
            ZStack {
                Text(title).font(.headline).opacity(busy ? 0 : 1)
                if busy { ProgressView().tint(.white) }
            }.frame(maxWidth: .infinity, minHeight: 28)
        }
        .buttonStyle(.borderedProminent)
        .tint(.pine)
        .controlSize(.large)
        .buttonBorderShape(.capsule)
        .disabled(busy || disabled)
    }
}

struct Login: View {
    @Environment(Client.self) private var client
    @State private var user = ""
    @State private var pass = ""
    @State private var confirm = ""
    @State private var recover = false
    @Environment(\.scenePhase) private var scene
    @State private var name = ""
    @State private var code = ""
    @State private var mode = 0
    @State private var setup = false
    @FocusState private var field: Int?
    private var busy: Bool { client.chat.str("state") == "connecting" || client.device.flag("busy") }
    private var configured: Bool { client.device.flag("configured") }
    private var title: String { ["登录", "创建账号", "恢复账号"][mode] }
    private var complete: Bool {
        guard Username.normalized(user) != nil, !pass.isEmpty else { return false }
        if mode == 1 {
            return Nickname.issue(name).isEmpty && Password.fits(pass) && Password.same(pass, confirm)
        }
        return mode != 2 || code.count == 32
    }

    var body: some View {
        NavigationStack {
            GeometryReader { frame in
                ScrollView {
                    VStack(spacing: 26) {
                        VStack(spacing: 16) {
                            Brand(size: 78)
                            Text("CipherChat").font(.largeTitle.bold()).tracking(-0.8)
                            if !configured {
                                Text("选择聊天服务器，开始加密对话。")
                                    .foregroundStyle(.secondary).multilineTextAlignment(.center)
                            }
                        }
                        if configured {
                            VStack(spacing: 16) {
                                if mode < 2 {
                                    Picker("账号操作", selection: $mode) {
                                        Text("登录").tag(0)
                                        Text("注册").tag(1)
                                    }.pickerStyle(.segmented)
                                } else {
                                    Text("恢复账号").font(.title2.bold())
                                    Text("使用管理员提供的一次性恢复码。原设备将失效，旧历史不会迁移。")
                                        .font(.callout).foregroundStyle(.secondary)
                                }
                                fields
                                if mode == 1 {
                                    Text("用户名用 3 至 24 位英文字母、数字或下划线。每个账号绑定一台设备，另一台设备请单独注册。")
                                        .font(.footnote).foregroundStyle(.secondary)
                                        .frame(maxWidth: .infinity, alignment: .leading)
                                    if !name.isEmpty && !Nickname.issue(name).isEmpty {
                                        Text(Nickname.issue(name)).font(.footnote).foregroundStyle(.red)
                                            .frame(maxWidth: .infinity, alignment: .leading)
                                    }
                                } else if !user.isEmpty && Username.normalized(user) == nil && field != 0 {
                                    Text("用户名可带 @，使用 3 至 24 位英文字母、数字或下划线。")
                                        .font(.footnote).foregroundStyle(.secondary)
                                }
                                if !client.chat.str("problem").isEmpty {
                                    Text(client.chat.str("problem")).font(.footnote).foregroundStyle(.red)
                                }
                                Submit(title: title, busy: busy, disabled: !complete) {
                                    submit()
                                }.accessibilityIdentifier("account.submit")
                                if mode != 1 {
                                    Button(mode == 0 ? "使用恢复码" : "返回登录") {
                                        mode = mode == 0 ? 2 : 0
                                    }.font(.callout).disabled(busy)
                                }
                            }
                            Button { setup = true } label: {
                                Label("连接设置", systemImage: "server.rack")
                                    .font(.subheadline.weight(.medium)).foregroundStyle(Color.jade)
                                    .frame(minHeight: 44).contentShape(Rectangle())
                            }
                            .accessibilityLabel("连接设置").accessibilityIdentifier("account.connection").disabled(busy)
                        } else {
                            Submit(title: "设置服务器") { setup = true }
                                .accessibilityIdentifier("server.open")
                            Label("消息和文件采用端到端加密", systemImage: "lock.fill")
                                .font(.footnote).foregroundStyle(.secondary)
                        }
                    }
                    .frame(maxWidth: frame.size.width >= 700 ? 406 : 368)
                    .padding(.horizontal, 26).padding(.vertical, 28)
                    .frame(maxWidth: .infinity, minHeight: frame.size.height)
                }
                .scrollDismissesKeyboard(.interactively)
            }
            .background(Color(uiColor: .systemGroupedBackground))
            .sheet(isPresented: $setup, onDismiss: {
                client.probe = ""
                client.send("discardRoot")
            }) { Connection() }
            .onAppear { user = client.device.str("username") }
            .onChange(of: mode) { _, _ in
                pass = ""; confirm = ""; code = ""; field = nil
                client.send("resetForm")
            }
            .onChange(of: scene) { _, phase in
                if phase == .background { pass = ""; confirm = ""; code = ""; recover = false }
            }
            .confirmationDialog("将账号迁移到本机？", isPresented: $recover, titleVisibility: .visible) {
                Button("确认更换设备", role: .destructive) { authenticate() }
            } message: { Text("原设备将失去访问权限，旧设备上的历史记录不会迁移。") }
            .record(configured ? "login" : "setup")
        }
    }
    private var fields: some View {
        VStack(spacing: 0) {
            TextField("用户名", text: $user).textContentType(.username)
                .textInputAutocapitalization(.never).autocorrectionDisabled()
                .keyboardType(.asciiCapable).focused($field, equals: 0)
                .accessibilityIdentifier("account.name")
                .submitLabel(.next).onSubmit { field = mode == 0 ? 2 : 1 }
                .frame(minHeight: 54)
            Divider()
            if mode != 0 {
                if mode == 1 {
                    TextField("昵称（最多 24 个字，不含空格）", text: $name).focused($field, equals: 1)
                        .accessibilityIdentifier("account.nickname")
                        .submitLabel(.next).onSubmit { field = 2 }.frame(minHeight: 54)
                } else {
                    SecureField("一次性恢复码", text: $code).focused($field, equals: 1)
                        .textInputAutocapitalization(.never).autocorrectionDisabled().frame(minHeight: 54)
                }
                Divider()
            }
            SecureField(mode == 1 ? "密码（12 至 256 字节）" : "密码", text: $pass)
                .textContentType(mode == 1 ? .newPassword : .password)
                .accessibilityIdentifier("account.password")
                .focused($field, equals: 2).submitLabel(mode == 1 ? .next : .go)
                .onSubmit { if mode == 1 { field = 3 } else { submit() } }.frame(minHeight: 54)
            if mode == 1 {
                Divider()
                SecureField("再次输入密码", text: $confirm).textContentType(.newPassword)
                    .accessibilityIdentifier("account.confirm")
                    .focused($field, equals: 3).submitLabel(.go)
                    .onSubmit { submit() }.frame(minHeight: 54)
                if !pass.isEmpty && !Password.fits(pass) && (field != 2 || pass.utf8.count > 256) {
                    Text("密码需要 12 至 256 个字节。")
                        .font(.footnote).foregroundStyle(.red).padding(.bottom, 12)
                } else if !confirm.isEmpty && !Password.same(pass, confirm) {
                    Text("两次输入的密码不同").font(.footnote).foregroundStyle(.red).padding(.bottom, 12)
                }
            }
        }
        .padding(.horizontal).background(Color(uiColor: .secondarySystemGroupedBackground),
                                         in: RoundedRectangle(cornerRadius: 18))
        .disabled(busy)
    }
    private func submit() {
        guard !busy else { return }
        guard complete else {
            if mode == 1 { client.notify("请检查用户名、昵称和两次输入的密码") }
            if mode == 2 && code.count != 32 { client.notify("请输入 32 位恢复码") }
            return
        }
        field = nil
        if mode == 2 {
            recover = true
        } else { authenticate() }
    }
    private func authenticate() {
        guard !busy && !pass.isEmpty else { return }
        guard let account = Username.normalized(user) else { return }
        client.send("login", [account, pass, name, mode, code])
        pass = ""
        confirm = ""
        code = ""
    }
}

struct Connection: View {
    @Environment(Client.self) private var client
    @Environment(\.dismiss) private var dismiss
    @State private var host = ""
    @State private var port = ""
    private var changed: Bool {
        host != client.device.str("host") || Int(port) != client.device.int("port") || client.device.flag("selectedRoot")
    }
    var body: some View {
        NavigationStack {
            Form {
                Section {
                    LabeledContent("地址") {
                        TextField("域名或 IP 地址", text: $host)
                            .multilineTextAlignment(.trailing).keyboardType(.URL)
                            .autocorrectionDisabled().textInputAutocapitalization(.never)
                            .accessibilityIdentifier("server.host")
                    }
                    LabeledContent("端口") {
                        TextField("18443", text: $port)
                            .multilineTextAlignment(.trailing).keyboardType(.numberPad)
                            .accessibilityIdentifier("server.port")
                    }
                } header: { Text("服务器") } footer: {
                    Text("地址只填域名或 IP，端口单独填写。不要加 https:// 或路径。")
                }
                Section {
                    Button { client.send("pick", ["certificate"]) } label: {
                        Label(client.prints.isEmpty ? "选取根证书" : "更换根证书", systemImage: "doc.badge.plus")
                    }
                    if !client.prints.isEmpty {
                        Text("证书指纹（SHA-256）").font(.footnote).foregroundStyle(.secondary)
                        Text(client.prints).font(.caption.monospaced()).textSelection(.enabled)
                            .accessibilityIdentifier("server.identity")
                    }
                } header: { Text("服务器身份") } footer: {
                    Text("选择管理员提供的公开根证书（.pem），通过可信渠道核对指纹。请勿导入私钥。")
                }
                if client.device.flag("configured") {
                    Section {
                        Button("验证已保存的连接") {
                            client.probe = "正在验证…"
                            client.send("probe")
                        }.disabled(changed).accessibilityIdentifier("server.verify")
                        if !changed && !client.probe.isEmpty { Text(client.probe).font(.callout) }
                    } footer: {
                        if changed { Text("保存更改后再验证连接。切换服务器会打开独立的本机资料。") }
                    }
                }
                Section { Installation() }
            }
            .disabled(client.device.flag("busy"))
            .navigationTitle("连接设置").navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) {
                    Button("取消") { dismiss() }.accessibilityIdentifier("server.cancel")
                }
                ToolbarItem(placement: .confirmationAction) {
                    Button("保存") { client.send("connection", [2, host, Int(port) ?? 0, client.prints]) }
                        .disabled(client.device.flag("busy") || host.isEmpty || client.prints.isEmpty ||
                                  !(1...65535).contains(Int(port) ?? 0))
                }
            }
            .overlay(alignment: .top) { Banner() }
            .onAppear {
                host = client.device.str("host"); port = String(client.device.int("port"))
                client.probe = ""
                client.send("prints")
            }
            .onChange(of: changed) { _, _ in client.probe = "" }
            .onChange(of: client.prints) { _, _ in client.probe = "" }
            .record("connection")
        }
    }
}

struct Unlock: View {
    @Environment(Client.self) private var client
    @Environment(\.scenePhase) private var scene
    @State private var pass = ""
    var body: some View {
        ScrollView {
            VStack(spacing: 22) {
                Brand(size: 64)
                Text("CipherChat 已锁定").font(.title2.bold())
                SecureField("应用锁口令", text: $pass)
                    .textContentType(.password).submitLabel(.go).onSubmit { unlock() }
                    .accessibilityIdentifier("unlock.input")
                    .padding().background(.thinMaterial, in: RoundedRectangle(cornerRadius: 16))
                if !client.gate.str("warning").isEmpty {
                    Text(client.gate.str("warning")).font(.callout).foregroundStyle(.red)
                }
                Submit(title: "解锁", disabled: pass.isEmpty) { unlock() }
                    .accessibilityIdentifier("unlock.submit")
                if client.gate.flag("enrolled") && client.gate.flag("supported") {
                    Button("使用生物识别") { client.send("face") }
                }
            }.frame(maxWidth: 360).padding(24).padding(.top, 84)
        }
        .onChange(of: scene) { _, phase in if phase == .background { pass = "" } }
    }
    private func unlock() {
        guard !pass.isEmpty else { return }
        client.send("unlock", [pass])
        pass = ""
    }
}
