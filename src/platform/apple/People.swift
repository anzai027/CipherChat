import SwiftUI

private struct Contact: Identifiable {
    let data: Fields
    var id: String { data.str("account") }
}

struct Person: View {
    let data: Fields
    var subtitle: String? = nil
    var body: some View {
        HStack(spacing: 12) {
            Avatar(key: "p/" + data.str("account"), name: data.str("name"), glyph: data.str("avatar"), size: 42)
            VStack(alignment: .leading, spacing: 3) {
                Text(data.str("name").isEmpty ? data.str("username") : data.str("name")).font(.body.weight(.medium))
                Text(subtitle ?? ("@" + data.str("username"))).font(.footnote).foregroundStyle(.secondary)
            }.lineLimit(1)
            Spacer(minLength: 4)
        }.padding(.vertical, 2).contentShape(Rectangle())
    }
}

struct Directory: View {
    @Environment(Client.self) private var client
    @Environment(Route.self) private var route
    @State private var text = ""
    private var friends: [Fields] {
        client.friends.filter { text.isEmpty || $0.str("name").localizedStandardContains(text)
            || $0.str("username").localizedStandardContains(text) }
    }
    var body: some View {
        List {
            if !client.requests.isEmpty {
                Section("好友申请") {
                    ForEach(client.requests.map { Contact(data: $0) }) { entry in
                        let item = entry.data
                        HStack {
                            Person(data: item)
                            if item.flag("incoming") {
                                Menu("处理") {
                                    Button("接受申请") { client.send("relate", [item.str("account"), "accept"]) }
                                    Button("拒绝", role: .destructive) { client.send("relate", [item.str("account"), "reject"]) }
                                }.buttonStyle(.bordered)
                            } else {
                                Text("等待回复").font(.caption).foregroundStyle(.secondary)
                            }
                        }
                    }
                }
            }
            Section("好友") {
                if friends.isEmpty {
                    Button("通过用户名添加好友", systemImage: "person.crop.circle.badge.plus") { route.sheet = .add }
                }
                ForEach(friends.map { Contact(data: $0) }) { entry in
                    let item = entry.data
                    Button { route.show("p/" + item.str("account"), using: client) } label: {
                        HStack {
                            Person(data: item)
                            if let row = client.people.first(where: { $0.str("account") == item.str("account") }), row.flag("online") {
                                Text("在线").font(.caption).foregroundStyle(Color.jade)
                            }
                        }
                    }.buttonStyle(.plain).accessibilityIdentifier("friend." + item.str("username"))
                }
            }
            if !client.blocks.isEmpty {
                Section("已屏蔽") {
                    ForEach(client.blocks.map { Contact(data: $0) }) { entry in
                        let item = entry.data
                        HStack {
                            Person(data: item)
                            Button("解除") { client.send("relate", [item.str("account"), "unblock"]) }
                                .buttonStyle(.borderless)
                        }
                    }
                }
            }
        }
        .listStyle(.plain).navigationTitle("联系人")
        .searchable(text: $text, prompt: "搜索联系人")
        .toolbar {
            Button("添加好友", systemImage: "person.badge.plus") { route.sheet = .add }
        }
        .record("people")
    }
}

struct AddFriend: View {
    @Environment(Client.self) private var client
    @Environment(Route.self) private var route
    @State private var name = ""
    @State private var lookup = ""
    var body: some View {
        Form {
            Section {
                TextField("对方的完整用户名", text: $name)
                    .textInputAutocapitalization(.never).autocorrectionDisabled().keyboardType(.asciiCapable)
                    .submitLabel(.search).onSubmit { find() }
                Button("查找", systemImage: "magnifyingglass") { find() }.disabled(name.trimmingCharacters(in: .whitespaces).isEmpty)
            } footer: {
                Text("你的用户名是 @\(client.profile.str("username"))")
            }
            if !lookup.isEmpty && lookup == name {
                if !client.chat.flag("searched") { ProgressView("正在查找") }
                else if client.match.str("username") == lookup {
                    let id = client.match.str("account")
                    Section {
                        Person(data: client.match)
                        if client.friends.contains(where: { $0.str("account") == id }) {
                            Button("发消息") { route.show("p/" + id, using: client) }
                        } else if let request = client.requests.first(where: { $0.str("account") == id }) {
                            if request.flag("incoming") {
                                Button("接受好友申请") { client.send("relate", [id, "accept"]) }
                            } else { Label("已发送申请", systemImage: "checkmark") }
                        } else if id != client.profile.str("account") {
                            Button("发送好友申请") { client.send("relate", [id, "request"]) }
                        }
                    }
                } else { Text("未找到该用户").foregroundStyle(.secondary) }
            }
        }
        .navigationTitle("添加好友")
    }
    private func find() {
        name = name.trimmingCharacters(in: .whitespacesAndNewlines)
        if name.first == "@" { name.removeFirst() }
        guard !name.isEmpty else { return }
        lookup = name
        client.send("search", [lookup])
    }
}

struct GroupEditor: View {
    let mode: Sheet
    @Environment(Client.self) private var client
    @Environment(Route.self) private var route
    @State private var name = ""
    @State private var avatar = ""
    @State private var search = ""
    @State private var selected = Set<String>()
    private var people: [Fields] {
        let members = Set(client.group.rows("members").map { $0.str("account") })
        let offers = Set(client.group.rows("pending").map { $0.str("account") })
        return client.friends.filter { item in
            let id = item.str("account")
            if mode == .invite && (members.contains(id) || offers.contains(id)) { return false }
            return search.isEmpty || item.str("name").localizedStandardContains(search) ||
                item.str("username").localizedStandardContains(search)
        }
    }
    var body: some View {
        Form {
            if mode != .invite {
                Section("群资料") {
                    TextField("群名称", text: $name)
                    TextField("头像符号（可选）", text: $avatar)
                }
            }
            if mode != .rename {
                Section {
                    TextField("搜索好友", text: $search)
                    ForEach(people.map { Contact(data: $0) }) { entry in
                        let item = entry.data
                        let account = entry.id
                        let allowed = client.candidates.contains(account)
                        Button {
                            if !allowed {
                                route.show("p/" + account, using: client)
                            } else if selected.contains(account) {
                                selected.remove(account)
                            } else if mode == .invite {
                                selected = [account]
                            } else if selected.count < 19 {
                                selected.insert(account)
                            }
                        } label: {
                            HStack {
                                Person(data: item)
                                if allowed {
                                    Image(systemName: selected.contains(account) ? "checkmark.circle.fill" : "circle")
                                        .foregroundStyle(Color.jade)
                                } else { Text("去核验").font(.caption).foregroundStyle(Color.jade) }
                            }
                        }.buttonStyle(.plain)
                    }
                } header: { Text("已选 \(selected.count) 人") } footer: {
                    Text("邀请前请先核验对方设备。群聊最多 20 人，成员变化后会重新检查权限。")
                }
            }
            Button(mode == .invite ? "邀请加入" : mode == .rename ? "保存群资料" : "创建群聊") {
                switch mode {
                case .group: client.send("create", [name, avatar, Array(selected)])
                case .invite:
                    if let id = selected.first { client.send("group", ["invite", id]); route.sheet = nil }
                default: client.send("group", ["edit", "", name, avatar]); route.sheet = nil
                }
            }
            .disabled((mode != .invite && name.trimmingCharacters(in: .whitespaces).isEmpty) ||
                      (mode != .rename && selected.isEmpty))
        }
        .navigationTitle(mode == .invite ? "邀请成员" : mode == .rename ? "编辑群资料" : "发起群聊")
        .onAppear {
            if mode == .rename { name = client.title; avatar = client.group.str("avatar") }
            else { client.send("prepare") }
        }
    }
}
