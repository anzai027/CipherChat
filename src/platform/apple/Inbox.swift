import SwiftUI

extension ThreadItem {
    var preview: String {
        if row.flag("invited") { return "邀请你加入群聊" }
        let file = row.str("filename")
        let value = row.str("preview")
        let snippet = file.isEmpty ? (value.hasPrefix("↳ ") ? String(value.dropFirst(2)) : value) : file
        let author = row.str("author")
        if snippet.isEmpty { return room ? "群聊" : "开始聊天" }
        return (room && !author.isEmpty ? author + " · " : "") + snippet.replacingOccurrences(of: "\n", with: " ")
    }
    var icon: String {
        if row.flag("invited") { return "person.badge.plus" }
        if !row.str("filename").isEmpty { return row.str("kind") == "photo" ? "photo" : "doc" }
        return row.str("preview").hasPrefix("↳ ") ? "arrowshape.turn.up.left" : ""
    }
    var timestamp: String {
        let value = row.int("last")
        guard value > 0 else { return "" }
        let date = Date(timeIntervalSince1970: Double(value) / 1000)
        if Calendar.current.isDateInToday(date) { return date.formatted(date: .omitted, time: .shortened) }
        if Calendar.current.isDateInYesterday(date) { return "昨天" }
        return date.formatted(.dateTime.month(.defaultDigits).day())
    }
}

struct ThreadRow: View {
    let item: ThreadItem
    let entry: Draft
    private var draft: String { entry.text }
    @ScaledMetric(relativeTo: .body) private var size: CGFloat = 52
    @Environment(\.dynamicTypeSize) private var type
    @Environment(\.accessibilityDifferentiateWithoutColor) private var words
    private var row: Fields { item.row }
    private var unread: Int { row.int("unread") }
    private var muted: Bool { row.flag("muted") }
    private var stacked: Bool { type >= .xxLarge || (words && !row.str("mark").isEmpty) }
    @ViewBuilder private var metadata: some View {
        if !row.str("mark").isEmpty { Receipt(mark: row.str("mark")) }
        Text(item.timestamp).font(.caption)
            .foregroundStyle(unread > 0 && !muted ? Color.jade : Color(uiColor: .stamp))
            .lineLimit(1).layoutPriority(1)
    }
    var body: some View {
        HStack(spacing: 12) {
            Avatar(key: item.id, name: item.name, glyph: row.str("avatar"), faces: row.rows("faces"), size: min(size, 74))
            VStack(alignment: .leading, spacing: 5) {
                HStack(spacing: 5) {
                    Text(item.name).font(.body.weight(.semibold)).lineLimit(type.isAccessibilitySize ? 2 : 1)
                    if row.flag("pinned") { Image(systemName: "pin.fill").accessibilityLabel("已置顶") }
                    if muted { Image(systemName: "bell.slash.fill").accessibilityLabel("已静音") }
                    Spacer(minLength: 4)
                    if !stacked { metadata }
                }
                HStack(spacing: 5) {
                    if !draft.isEmpty {
                        Text("草稿").foregroundStyle(.orange).fontWeight(.medium).lineLimit(1)
                    } else if !item.icon.isEmpty {
                        Image(systemName: item.icon).font(.footnote)
                    }
                    Text(draft.isEmpty ? item.preview : draft).lineLimit(type.isAccessibilitySize ? 2 : 1)
                    Spacer(minLength: 2)
                    if unread > 0 {
                        Text(unread > 99 ? "99+" : String(unread)).font(.caption.bold().monospacedDigit())
                            .foregroundStyle(muted ? Color.primary : Color.white)
                            .padding(.horizontal, 6).frame(minWidth: 22, minHeight: 22)
                            .background(muted ? Color(uiColor: .secondarySystemFill) : .pine, in: Capsule())
                            .accessibilityLabel("\(unread) 条未读").layoutPriority(1)
                    }
                }
                .font(.subheadline).foregroundStyle(.secondary)
                if stacked {
                    if type.isAccessibilitySize {
                        VStack(alignment: .leading, spacing: 2) { metadata }
                    } else {
                        HStack(spacing: 5) { metadata }
                    }
                }
            }
            .imageScale(.small)
        }
        .padding(.vertical, 5).contentShape(Rectangle())
        .accessibilityElement(children: .combine)
    }
}

struct Inbox: View {
    @Environment(Client.self) private var client
    @Environment(Route.self) private var route
    @State private var search = ""
    @State private var scope = 0
    @State private var clear: ThreadItem?
    var wide = false
    private let scopes = ["聊天", "未读", "群聊", "已静音"]
    private var rows: [ThreadItem] {
        let term = search.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !term.isEmpty || scope != 0 else { return client.inbox }
        return client.inbox.filter { item in
            if scope == 1 && item.row.int("unread") == 0 { return false }
            if scope == 2 && !item.room { return false }
            if scope == 3 && !item.row.flag("muted") { return false }
            let user = item.row.str("username")
            if term.hasPrefix("@") { return !user.isEmpty && user.localizedStandardContains(term.dropFirst().description) }
            return term.isEmpty || item.name.localizedStandardContains(term) || user.localizedStandardContains(term)
        }
    }

    var body: some View {
        @Bindable var route = route
        let current = rows
        List {
            if client.chat.str("state") == "connecting" {
                Label("正在重新连接", systemImage: "wifi.exclamationmark").foregroundStyle(.secondary)
            }
            ForEach(current) { item in
                Button { route.show(item.id, using: client) } label: {
                    ThreadRow(item: item, entry: route.draft(item.id))
                }
                .buttonStyle(.plain)
                .accessibilityIdentifier(item.room ? "thread.group" : "thread." + item.row.str("username"))
                .accessibilityAddTraits(wide && route.selection == item.id ? .isSelected : [])
                .record("thread")
                .listRowBackground(wide && route.selection == item.id ? Color.jade.opacity(0.13) : Color.clear)
                .contextMenu { actions(item) }
                .swipeActions(edge: .leading) {
                    if item.row.int("unread") > 0 {
                        Button("已读", systemImage: "envelope.open") { client.send("mark", [item.id]) }.tint(.jade)
                    }
                    pin(item)
                }
                .swipeActions(edge: .trailing, allowsFullSwipe: false) {
                    erase(item)
                    mute(item)
                }
            }
        }
        .listStyle(.plain)
        .overlay {
            if current.isEmpty {
                if !search.isEmpty {
                    ContentUnavailableView.search(text: search)
                } else if scope != 0 {
                    ContentUnavailableView("这里还没有会话", systemImage: "line.3.horizontal.decrease.circle")
                } else {
                    ContentUnavailableView {
                        Label("开始第一段对话", systemImage: "bubble.left.and.bubble.right")
                            .symbolRenderingMode(.hierarchical).foregroundStyle(Color.jade)
                    } description: {
                        Text("通过用户名添加好友，或接受好友申请。")
                    } actions: {
                        Button("添加好友") { route.sheet = .add }.buttonStyle(.bordered)
                    }
                }
            }
        }
        .scrollDismissesKeyboard(wide ? .immediately : .interactively)
        .onScrollPhaseChange { _, phase in
            // 滚动分栏时让出被聊天键盘遮住的会话。
            if wide && phase == .interacting && route.viewport.writing { route.viewport.writing = false }
        }
        .searchable(text: $search, isPresented: $route.find, prompt: wide ? "搜索会话" : "搜索昵称、用户名或群聊")
        .navigationTitle(scopes[scope])
        .toolbar {
            ToolbarItem(placement: .primaryAction) {
                Menu {
                    Button("添加好友", systemImage: "person.badge.plus") { route.sheet = .add }
                    Button("发起群聊", systemImage: "person.2.badge.plus") { route.sheet = .group }
                } label: { Image(systemName: "square.and.pencil") }
                .accessibilityLabel("新建对话")
            }
            ToolbarItem(placement: .topBarLeading) {
                Menu {
                    Picker("会话筛选", selection: $scope) {
                        ForEach(0..<scopes.count, id: \.self) { i in
                            Text(i == 0 ? "全部会话" : scopes[i]).tag(i)
                        }
                    }
                } label: { Image(systemName: scope == 0 ? "line.3.horizontal.decrease" : "line.3.horizontal.decrease.circle.fill") }
                .accessibilityLabel("筛选会话")
            }
        }
        .confirmationDialog("清空本机聊天记录？", isPresented: Binding(
            get: { clear != nil }, set: { if !$0 { clear = nil } }
        ), titleVisibility: .visible, presenting: clear) { item in
            Button("清空记录", role: .destructive) {
                route.draft(item.id).text = ""
                client.send("clear", [item.id, true])
            }
        } message: { item in Text("仅清空与「\(item.name)」的本机记录。待发送的消息将保留。") }
        .record("inbox")
    }

    @ViewBuilder private func actions(_ item: ThreadItem) -> some View {
        pin(item)
        mute(item)
        if item.row.int("unread") > 0 {
            Button("标为已读", systemImage: "envelope.open") { client.send("mark", [item.id]) }
        }
        Divider()
        erase(item)
    }
    private func erase(_ item: ThreadItem) -> some View {
        Button("清空记录", systemImage: "trash", role: .destructive) { clear = item }
    }
    private func pin(_ item: ThreadItem) -> some View {
        let value = item.row.flag("pinned")
        return Button(value ? "取消置顶" : "置顶", systemImage: value ? "pin.slash" : "pin") {
            client.send("configure", [item.id, !value, item.row.flag("muted")])
        }.tint(.orange)
    }
    private func mute(_ item: ThreadItem) -> some View {
        let value = item.row.flag("muted")
        return Button(value ? "取消静音" : "静音", systemImage: value ? "bell" : "bell.slash") {
            client.send("configure", [item.id, item.row.flag("pinned"), !value])
        }.tint(.indigo)
    }
}
