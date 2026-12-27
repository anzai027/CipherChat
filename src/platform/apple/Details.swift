import SwiftUI

private struct Decision {
    let label: String
    let subject: String
    let key: String
    let action: String
    let target: String
    let epoch: String
}

struct Details: View {
    @Environment(Client.self) private var client
    @Environment(Route.self) private var route
    @State private var decision: Decision?
    private var room: Bool { client.key.hasPrefix("g/") }
    private var info: Fields { room ? client.group : client.contact }
    private var owner: Bool { info.str("role") == "owner" }
    private var editor: Bool { owner || info.str("role") == "admin" }
    private var member: Bool { info.flag("joined") && !info.flag("dissolved") }
    private func toggle(_ name: String) -> Binding<Bool> {
        Binding(get: { info.flag(name) }, set: { flag in
            client.send("settings", [name == "pinned" ? flag : info.flag("pinned"), name == "muted" ? flag : info.flag("muted")])
        })
    }
    var body: some View {
        Form {
            Section {
                VStack(spacing: 8) {
                    Avatar(key: client.key, name: client.title, glyph: info.str("avatar"), faces: info.rows("faces"), size: 86)
                    Text(client.title).font(.title2.bold())
                    if room {
                        Text(member ? "\(info.rows("members").count) 位成员" : info.flag("invited") ? "待接受邀请" : "已结束的群聊")
                            .font(.subheadline).foregroundStyle(.secondary)
                    } else if client.archived {
                        Text("已非好友，仅显示本机记录").font(.footnote).foregroundStyle(.secondary)
                    } else {
                        Text("@\(info.str("username")) · \(info.flag("online") ? "在线" : "离线")")
                            .font(.subheadline).foregroundStyle(.secondary)
                        if !info.str("bio").isEmpty { Text(info.str("bio")).font(.callout) }
                    }
                    Menu("本机头像") {
                        Button("从照片中选取") { client.send("pick", ["portrait", client.key]) }
                        if !client.photos.str(client.key).isEmpty {
                            Button("移除照片", role: .destructive) { client.send("resetPhoto", [client.key]) }
                        }
                    }.font(.callout)
                }.frame(maxWidth: .infinity).padding(.vertical).multilineTextAlignment(.center)
            }
            Section {
                Button("查找聊天记录", systemImage: "magnifyingglass") { route.sheet = .history }
                if !room && !client.archived {
                    Button("安全号码与二维码", systemImage: "qrcode") { route.sheet = .verify }
                }
                Toggle("置顶会话", isOn: toggle("pinned"))
                Toggle("消息静音", isOn: toggle("muted"))
            }
            if room && member { roster }
            Section {
                Button("清空本机记录", role: .destructive) { ask("清空本机记录", "clear") }
                if !room && !client.archived {
                    Button("移除好友", role: .destructive) { ask("移除好友", "remove") }
                    Button("加入黑名单", role: .destructive) { ask("加入黑名单", "block") }
                }
                if room && member {
                    Button(owner ? "解散群聊" : "退出群聊", role: .destructive) {
                        ask(owner ? "解散群聊" : "退出群聊", owner ? "dissolve" : "leave")
                    }
                }
            }
        }
        .navigationTitle(room ? "群聊资料" : "联系人资料")
        .navigationBarTitleDisplayMode(.inline)
        .confirmationDialog(decision?.label ?? "", isPresented: Binding(
            get: { decision != nil }, set: { if !$0 { decision = nil } }
        ), titleVisibility: .visible, presenting: decision) { item in
            Button(item.label, role: item.action == "promote" ? nil : .destructive) {
                guard client.key == item.key, info.str("epoch") == item.epoch else {
                    client.notify("会话或群成员已变化，请重新确认")
                    return
                }
                if item.action == "clear" {
                    route.draft(item.key).text = ""
                    client.send("clear", [item.key, true])
                } else if room {
                    client.manage(item.action, member: item.target, version: item.epoch)
                } else {
                    client.send("relate", [client.chat.str("peer"), item.action])
                }
            }
        } message: { item in
            Text(item.action == "clear" ? "仅删除本机的聊天记录，保留待发送消息。" : "确认对「\(item.subject)」执行此操作？")
        }
        .record("details")
    }

    private func ask(_ label: String, _ action: String, _ person: Fields = [:]) {
        decision = Decision(label: label, subject: person.isEmpty ? client.title : person.str("name"), key: client.key,
                            action: action, target: person.str("account"), epoch: info.str("epoch"))
    }

    @ViewBuilder private var roster: some View {
        let members = info.rows("members") + info.rows("pending")
        Section("成员") {
            if editor {
                Button("邀请成员", systemImage: "person.badge.plus") { route.sheet = .invite }
                Button("编辑群资料", systemImage: "pencil") { route.sheet = .rename }
            }
            Button("刷新群成员", systemImage: "arrow.clockwise") { client.send("group", ["sync"]) }
            ForEach(members.indices, id: \.self) { i in
                let person = members[i]
                let id = person.str("account")
                let role = person.str("role")
                let me = id == client.profile.str("account")
                let label = person.flag("invited") ? "等待接受邀请" : me ? "我" :
                    person.str("trust") == "changed" ? "身份已变化" : person.str("trust") == "verified" ? "已核验" : "未核验"
                HStack {
                    Person(data: person, subtitle: label)
                    if role == "owner" || role == "admin" {
                        Text(role == "owner" ? "群主" : "管理员").font(.caption).foregroundStyle(.secondary)
                    }
                    if !me && (editor || client.friends.contains { $0.str("account") == id }) {
                        Menu {
                            if person.flag("invited") && editor {
                                Button("撤回邀请", role: .destructive) { ask("撤回邀请", "cancel", person) }
                            } else {
                                if client.friends.contains(where: { $0.str("account") == id }) {
                                    Button("打开私聊") { route.show("p/" + id, using: client) }
                                }
                                if owner {
                                    if role == "member" { Button("设为管理员") { ask("设为管理员", "promote", person) } }
                                    if role == "admin" { Button("撤销管理员") { ask("撤销管理员", "demote", person) } }
                                    if person.str("trust") == "changed" {
                                        Button("更新已核验设备") { ask("更新已核验设备", "replace", person) }
                                    }
                                    Button("转让群主", role: .destructive) { ask("转让群主", "transfer", person) }
                                }
                                if owner || (editor && role == "member") {
                                    Button("移出群聊", role: .destructive) { ask("移出群聊", "remove", person) }
                                }
                            }
                        } label: { Image(systemName: "ellipsis.circle").frame(width: 36, height: 44) }
                        .accessibilityLabel("管理" + person.str("name"))
                    }
                }
            }
        }
    }
}

struct Verification: View {
    @Environment(Client.self) private var client
    @State private var confirm = ""
    @State private var image: UIImage?
    @State private var scan = ""
    @State private var account = ""
    private var trust: String { client.chat.str("trust") }
    private var formatted: String {
        let digits = Array(client.digits.filter(\.isNumber))
        return stride(from: 0, to: digits.count, by: 5).map { String(digits[$0..<min($0+5, digits.count)]) }.joined(separator: " ")
    }

    var body: some View {
        Form {
            Section {
                HStack {
                    Spacer()
                    if let image {
                        Image(uiImage: image).interpolation(.none).resizable().scaledToFit().frame(maxWidth: 270)
                            .padding(10).background(.white, in: RoundedRectangle(cornerRadius: 16))
                            .accessibilityLabel("双方的安全号码二维码")
                            .accessibilityIdentifier("safety.qr")
                    } else if trust == "changed" || trust == "new" {
                        Image(systemName: trust == "changed" ? "exclamationmark.shield" : "person.badge.shield.checkmark")
                            .font(.largeTitle).foregroundStyle(.orange).padding()
                    }
                    Spacer()
                }
                Text(client.title).font(.headline)
                if !client.digits.isEmpty {
                    Text(formatted).font(.system(.body, design: .monospaced)).textSelection(.enabled)
                    Button("从照片核验二维码", systemImage: "photo") {
                        client.compared = nil
                        account = client.key
                        scan = client.digits
                    }
                    .disabled(client.device.flag("busy") || !client.online || trust == "changed")
                    .confirmationDialog("二维码来自独立可信渠道吗？", isPresented: Binding(
                        get: { !scan.isEmpty }, set: { if !$0 { scan = "" } }
                    ), titleVisibility: .visible, presenting: scan) { value in
                        Button("选择图片并核验") {
                            guard account == client.key, value == client.digits, !value.isEmpty else {
                                client.notify("会话或安全号码已变化，请重新核对")
                                return
                            }
                            client.send("pick", ["qr", client.chat.str("peer"), value, true])
                        }
                        Button("取消", role: .cancel) {}
                    } message: { _ in
                        Text("只选对方当面出示或通过其他可信方式发来的二维码。请勿使用本次聊天收到的图片。匹配成功后会将当前设备标为已核验。")
                    }
                }
                if let matched = client.compared {
                    HStack(alignment: .firstTextBaseline, spacing: 8) {
                        Image(systemName: matched ? "checkmark.circle.fill" : "exclamationmark.triangle.fill")
                            .foregroundStyle(matched ? Color.jade : Color.orange).accessibilityHidden(true)
                        VStack(alignment: .leading, spacing: 4) {
                            Text(matched ? "二维码与当前身份一致" : "二维码核验失败")
                                .font(.headline).accessibilityIdentifier("safety.result")
                            if !matched {
                                Text("图片无法识别或与当前身份不符。请与对方当面核实，不要直接确认。")
                                    .font(.footnote).foregroundStyle(.secondary)
                            }
                        }
                    }
                }
            } footer: {
                Text("当面或通过其他可信渠道逐组对比数字。二维码包含核验信息，请勿公开分享。")
            }
            Section {
                if trust == "verified" {
                    Label("身份已核验", systemImage: "checkmark.seal.fill").foregroundStyle(Color.jade)
                } else if trust == "new" {
                    Button("信任此设备") { account = client.key; confirm = "new" }
                } else if trust == "changed" {
                    Text("对方的设备身份已变化。请先通过可信渠道确认换机，再重新核对安全号码。")
                    Button("确认对方已换机", role: .destructive) { account = client.key; confirm = "changed" }
                } else if !client.digits.isEmpty {
                    if client.compared == false {
                        Button("改为手动核对数字") { client.compared = nil }
                    } else {
                        Button("安全号码完全一致") { account = client.key; confirm = client.digits }
                            .disabled(client.device.flag("busy") || !client.online)
                    }
                }
            }
        }
        .navigationTitle("核验身份")
        .onChange(of: client.digits, initial: true) { _, digits in
            image = nil
            if !digits.isEmpty { client.send("qr", [digits]) }
        }
        .onChange(of: client.qr, initial: true) { _, value in
            if value.isEmpty { image = nil; return }
            Pictures.shared.load(value, name: "qr", pixels: 288) { result in
                if client.qr == value { image = result }
            }
        }
        .confirmationDialog("确认设备身份", isPresented: Binding(
            get: { !confirm.isEmpty }, set: { if !$0 { confirm = "" } }
        ), titleVisibility: .visible, presenting: confirm) { value in
            Button(value == "changed" ? "更换并重新核验" : "确认") {
                guard account == client.key else { return }
                if value == "changed" { client.send("replace", [client.chat.str("peer"), true]) }
                else if value == "new" { client.send("accept") }
                else { client.send("verify", [value, true]) }
            }
        } message: { value in
            Text(value == "changed" ? "旧会话中待确认的密文可能失效。请确认对方确实更换了设备。" :
                 value == "new" ? "首次信任允许开始聊天。请继续核验号码以确认对方身份。" : "请确认你已逐组核对双方安全号码。")
        }
        .record("verify")
    }
}

struct History: View {
    @Environment(Client.self) private var client
    @Environment(Route.self) private var route
    @State private var query = ""
    @State private var term = ""
    var body: some View {
        List {
            if query.utf16.count > 256 { Text("关键字太长，请缩短后重试").foregroundStyle(.secondary) }
            else if client.chat.flag("looking") { ProgressView("正在查找") }
            else if !term.isEmpty && term == query && client.chat.str("keyword") == term {
                if client.chat.flag("searchFailed") { Text("查找失败，请重试") }
                else { matches }
            } else if query.isEmpty {
                Label("在本机会话中查找消息或文件名", systemImage: "text.magnifyingglass")
                    .foregroundStyle(.secondary)
            }
        }
        .navigationTitle("查找聊天记录")
        .searchable(text: $query, placement: .navigationBarDrawer(displayMode: .always), prompt: "输入关键字")
        .autocorrectionDisabled()
        .onSubmit(of: .search) {
            guard !client.chat.flag("looking") else { return }
            term = query.trimmingCharacters(in: .whitespacesAndNewlines)
            query = term
            if !term.isEmpty && term.utf16.count <= 256 { client.send("history", [term, false]) }
        }
    }

    @ViewBuilder private var matches: some View {
        let results = client.hits
        ForEach(results.indices, id: \.self) { index in
            let row = results[index]
            Button {
                client.focusID = ""
                client.send("hit", [term, index, row.str("id"), row.str("author")])
                route.sheet = nil
            } label: {
                VStack(alignment: .leading, spacing: 5) {
                    HStack {
                        Text(row.str("sender")).font(.headline)
                        Spacer()
                        Text(row.str("time")).font(.caption).foregroundStyle(.secondary)
                    }
                    Text(Excerpt.text(row.str("body"), term: term)).lineLimit(4)
                }
                .frame(maxWidth: .infinity, minHeight: 44, alignment: .leading)
                .foregroundStyle(.primary)
                .contentShape(Rectangle())
            }.accessibilityIdentifier("history.result")
        }
        if results.isEmpty {
            Text(client.chat.flag("moreMatches") ? "本页没有匹配的消息" : "没有更多匹配的消息")
                .foregroundStyle(.secondary).accessibilityIdentifier("history.empty")
        }
        if client.chat.flag("moreMatches") {
            Button("继续查找更早的记录") { client.send("history", [term, true]) }
                .accessibilityIdentifier("history.more")
        }
    }
}

struct MessageInfo: View {
    @Environment(Client.self) private var client
    var body: some View {
        Form {
            let row = client.details
            LabeledContent("发送时间", value: row.str("sent"))
            LabeledContent("状态") { Receipt(mark: row.str("mark")) }
            if row.flag("group") {
                Section("收件人") {
                    let list = client.targets
                    ForEach(list.indices, id: \.self) { i in
                        let person = list[i]
                        let progress = person.int("progress")
                        Person(data: person, subtitle: progress == 3 ? "已读" : progress == 2 ? "已认证解密" : person.str("state"))
                        if client.writable && (progress == 0 || progress == 1) {
                            Button("重试发送") { client.send("retryTarget", [person.str("id")]) }
                        }
                    }
                }
            } else {
                Text("单勾表示服务器已确认，灰色双勾表示对方设备已认证解密，蓝色双勾表示已读。")
                    .font(.footnote).foregroundStyle(.secondary)
            }
        }.navigationTitle("消息详情")
    }
}
