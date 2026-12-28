import SwiftUI
import UniformTypeIdentifiers

struct Room: View {
    @Environment(Client.self) private var client
    @Environment(Route.self) private var route
    @Environment(\.accessibilityReduceMotion) private var reduce
    let channel: String
    let session: Int
    var pane: Bool
    let viewport: Viewport
    @State private var visible = false
    @State private var dragging = false
    @State private var step: Int? = 0
    @State private var file: Export?
    private var group: Bool { client.key.hasPrefix("g/") }
    private var current: Fields { group ? client.group : client.contact }
    private var exposed: Bool {
        visible && !client.feed.waiting && session == client.epoch && channel == client.key && route.selection == channel &&
            route.sheet == nil && file == nil && client.preview == nil &&
            client.active && !client.shielding && !client.gate.flag("locked")
    }
    private var interactive: Bool {
        exposed && viewport.erase == nil && viewport.retry == nil &&
            !client.device.flag("busy") && !client.device.flag("pending")
    }
    private var watching: Bool {
        exposed && viewport.presented && viewport.bottom && !client.chat.flag("detached") && client.online
    }
    private var subtitle: String {
        if !client.online { return "正在重新连接…" }
        if group { return "\(current.rows("members").count) 位成员" }
        if client.archived { return "已非好友" }
        if current.flag("online") { return "在线" }
        let username = current.str("username")
        return username.isEmpty ? "" : "@" + username
    }

    var body: some View {
        VStack(spacing: 0) {
            if !client.chat.str("warning").isEmpty {
                Button {
                    client.send("acknowledge")
                } label: {
                    HStack {
                        Image(systemName: "exclamationmark.shield")
                        Text(client.chat.str("warning")).multilineTextAlignment(.leading)
                        Spacer()
                        Image(systemName: "xmark")
                    }.font(.footnote).padding(12)
                }.background(.thinMaterial)
            }
            ZStack(alignment: .bottomTrailing) {
                Paper(style: client.device.int("wallpaper"))
                if client.feed.waiting {
                    VStack(spacing: 12) {
                        Text("正在重新读取会话").font(.headline)
                        Button("重新加载") { client.send("refresh") }
                    }
                    .padding().background(.regularMaterial, in: RoundedRectangle(cornerRadius: 18))
                    .frame(maxWidth: .infinity, maxHeight: .infinity)
                    .onAppear { viewport.presented = false }
                } else {
                    Timeline(client: client, channel: channel, viewport: viewport, reduced: reduce || client.device.flag("reduced"), onChoice: choose)
                        .record("timeline")
                    EmptyRoom(client: client)
                }
            }
            if !client.feed.waiting && client.key == channel {
                if client.device.flag("pending") || !client.chat.str("fileStatus").isEmpty { Transfers().id(channel) }
                bottom.id(channel)
            }
        }
        .onDrop(of: [.data, .image, .fileURL], isTargeted: $dragging) { items in
            guard interactive, client.writable,
                  client.chat.flag("attachments"), !client.chat.flag("fileBusy"),
                  !client.chat.flag("fileRetry") else {
                client.notify("请先确认收件人身份，或等当前传输完成")
                return false
            }
            guard (1...20).contains(items.count) else {
                client.notify("一次最多选择 20 个文件")
                return false
            }
            CCCore.drop(items, key: client.key, epoch: client.epoch)
            return true
        }
        .overlay {
            if dragging {
                ZStack {
                    RoundedRectangle(cornerRadius: 20).fill(.regularMaterial)
                        .overlay(RoundedRectangle(cornerRadius: 20).strokeBorder(Color.jade,
                            style: StrokeStyle(lineWidth: 2, dash: [8, 5])))
                    Label("松开后确认附件", systemImage: "tray.and.arrow.down").font(.headline)
                }.padding().allowsHitTesting(false)
            }
        }
        .navigationBarTitleDisplayMode(.inline)
        .toolbar { if client.key == channel && route.selection == channel { title } }
        .onAppear { visible = true }
        .onDisappear { visible = false; watch(false) }
        .onChange(of: watching, initial: true) { _, shown in watch(shown) }
        .onChange(of: route.draft(channel).sent) { _, _ in
            if client.key == channel, route.selection == channel { viewport.last += 1 }
        }
        .confirmationDialog("在本机删除此消息？", isPresented: Binding(
            get: { viewport.erase != nil }, set: { if !$0 { viewport.erase = nil } }
        ), titleVisibility: .visible, presenting: viewport.erase) { item in
            Button("删除", role: .destructive) {
                guard exposed, client.feed.allows(item, key: channel, resend: false) else { return }
                client.send("erase", [item.message, item.author, true])
            }
        } message: { _ in Text("其他人的设备上仍会保留这条消息。") }
        .confirmationDialog("重新发送这条消息？", isPresented: Binding(
            get: { viewport.retry != nil }, set: { if !$0 { viewport.retry = nil } }
        ), titleVisibility: .visible, presenting: viewport.retry) { item in
            Button("重新发送") {
                guard exposed, client.writable, client.feed.allows(item, key: channel, resend: true) else { return }
                client.send("resend", [item.message, item.version])
            }
        } message: { _ in Text("将使用当前已确认的设备身份和群成员列表。") }
        .onChange(of: channel) { _, _ in file = nil }
        .modifier(ExportSheet(file: $file) { item in
            // 确认期间可能已切换会话、退出账号或锁定应用。
            guard session == client.epoch, channel == client.key, channel == route.selection,
                  client.active, !client.gate.flag("locked"),
                  let line = client.feed.rows.first(where: { item.matches($0) }) else { return }
            client.send("receive", [line.message, line.text, false])
        })
        .fullScreenCover(item: Binding(get: { client.preview }, set: { client.preview = $0 }),
                         onDismiss: finishPreview) { photo in
            Viewer(photo: photo) { result in
                step = result
                client.preview = nil
            }
        }
        .record("room")
    }

    // 等预览退场后再让系统接管导出窗口。
    private func finishPreview() {
        defer { step = 0 }
        guard client.epoch == session, client.key == channel else { return }
        if let step { client.send("release", [step]) }
        else if client.active && route.selection == channel && !client.gate.flag("locked") { client.send("save") }
        else { client.send("release", [0]) }
    }

    private func watch(_ shown: Bool) {
        guard session == client.epoch, client.key == channel else { return }
        client.send("reading", [shown])
    }

    @ToolbarContentBuilder private var title: some ToolbarContent {
        ToolbarItem(placement: .principal) {
            Button { info() } label: {
                VStack(spacing: 2) {
                    Text(client.title).font(.headline).foregroundStyle(.primary)
                    if !subtitle.isEmpty { Text(subtitle).font(.caption2).foregroundStyle(.secondary) }
                }.lineLimit(1)
            }.buttonStyle(.plain).accessibilityIdentifier("room.title")
        }
        if !pane || !route.inspector {
            ToolbarItem(placement: .primaryAction) {
                Button { info() } label: {
                    Avatar(key: client.key, name: client.title, glyph: current.str("avatar"), faces: current.rows("faces"), size: 34)
                }.accessibilityLabel(group ? "群聊资料" : "联系人资料")
            }
        }
    }
    private func info() {
        guard exposed else { return }
        viewport.writing = false
        if pane {
            withAnimation(reduce || client.device.flag("reduced") ? nil : .snappy) { route.inspector.toggle() }
        }
        else { route.sheet = .details }
    }
    @ViewBuilder private var bottom: some View {
        if group && current.flag("invited") {
            HStack {
                Button("拒绝邀请", role: .destructive) { client.manage("decline", version: current.str("epoch")) }
                Spacer()
                Button("加入群聊") { client.manage("accept", version: current.str("epoch")) }.buttonStyle(.borderedProminent)
            }.padding().background(.bar)
        } else if client.writable {
            if !group && client.chat.str("trust") == "unverified" {
                Button("核对安全号码后可发送文件", systemImage: "shield") { route.sheet = .verify }
                    .font(.footnote).padding(.vertical, 8)
            }
            Composer(viewport: viewport, key: channel, allowed: { interactive })
        } else if !group && !client.archived && ["new", "changed"].contains(client.chat.str("trust")) {
            Button(client.chat.str("trust") == "new" ? "确认对方设备" : "设备身份已变化，请重新核验", systemImage: "lock.shield") {
                route.sheet = .verify
            }
            .buttonStyle(.bordered).controlSize(.large).padding(.vertical, 10)
        } else {
            Text(!client.online ? "正在重新连接…" : client.archived ? "已非好友，保留本机记录" :
                 group ? "当前群聊暂不可发送消息" : "正在检查会话…")
                .font(.callout).foregroundStyle(.secondary).padding()
        }
    }
    private func choose(_ action: Choice, line: Line) {
        guard exposed, line.belongs(to: channel) else { return }
        switch action {
        case .copy: client.send("copy", [line.text]); client.notify("已复制，剪贴板将在一分钟后清除")
        case .reply:
            client.send("quote", [line.message, line.text])
            viewport.quoteID = line.id
            viewport.writing = true
        case .retry: client.send("retry", [line.message])
        case .details: client.send("details", [line.message]); route.sheet = .message
        case .receive:
            guard line.attachment else { return }
            file = Export(line)
        case .preview: client.send("receive", [line.message, line.text, true])
        case .resend: viewport.retry = line
        case .erase: viewport.erase = line
        case .locate:
            client.send("reference", [line.message, line.author, line.reply])
        }
    }
}

private struct EmptyRoom: View {
    let client: Client
    var body: some View {
        let _ = client.feed.revision
        if client.feed.rows.isEmpty {
            VStack(spacing: 8) {
                Text(client.title).font(.headline)
                if client.group.flag("invited") {
                    Text("邀请你加入群聊")
                } else if client.archived {
                    Text("本机暂无历史记录")
                } else {
                    Label("端到端加密", systemImage: "lock.fill").font(.subheadline).foregroundStyle(.secondary)
                }
            }.padding(18).background(.regularMaterial, in: RoundedRectangle(cornerRadius: 20))
                .frame(maxWidth: .infinity, maxHeight: .infinity).allowsHitTesting(false)
        }
    }
}

struct Transfers: View {
    @Environment(Client.self) private var client
    @State private var review = false
    private var pending: Bool { client.device.flag("pending") }
    var body: some View {
        HStack {
            if client.chat.flag("fileBusy") {
                if let value = client.chat["fraction"] as? Double, value >= 0 {
                    ProgressView(value: min(value, 1)).frame(maxWidth: 100)
                } else { ProgressView() }
            }
            Text(pending ? "已选择 \(client.device.rows("selection").count) 个附件" : client.chat.str("fileStatus")).font(.footnote)
            Spacer()
            if client.chat.flag("fileRetry") { Button("重试") { client.send("retryFile") } }
            if pending { Button("查看") { review = true } }
            Button("关闭", systemImage: "xmark.circle.fill") {
                if client.device.flag("pending") { client.send("resume", [true]) }
                else if client.chat.flag("fileBusy") || client.chat.flag("fileRetry") { client.send("cancelFile") }
                else { client.send("dismiss") }
            }.labelStyle(.iconOnly)
        }.padding(.horizontal).padding(.vertical, 8).background(.bar)
        .onChange(of: pending, initial: true) { _, value in review = value }
        .sheet(isPresented: $review) {
            AttachmentReview().presentationDetents([.medium, .large]).presentationDragIndicator(.visible)
        }
    }
}

private struct AttachmentReview: View {
    @Environment(Client.self) private var client
    @Environment(\.dismiss) private var dismiss
    var body: some View {
        let files = client.device.rows("selection")
        let total = files.reduce(Int64(0)) { $0 + Int64($1.int("bytes")) }
        NavigationStack {
            List {
                Section {
                    ForEach(files.indices, id: \.self) { index in
                        let file = files[index]
                        Label {
                            VStack(alignment: .leading, spacing: 4) {
                                Text(file.str("name")).lineLimit(2).truncationMode(.middle)
                                Text(ByteCountFormatter.string(fromByteCount: Int64(file.int("bytes")), countStyle: .file))
                                    .font(.caption).foregroundStyle(.secondary)
                            }
                        } icon: {
                            let image = ["jpg", "jpeg", "heic", "png"].contains((file.str("name") as NSString).pathExtension.lowercased())
                            Image(systemName: image ? "photo" : "doc.fill").foregroundStyle(Color.jade)
                        }
                    }
                } header: {
                    Text("发送给「\(client.title)」").accessibilityIdentifier("attachments.recipient")
                } footer: {
                    let bytes = ByteCountFormatter.string(fromByteCount: total, countStyle: .file)
                    Text("共 \(files.count) 个附件，\(bytes)。将按所示顺序逐个加密发送。")
                }
            }
            .navigationTitle("确认附件").navigationBarTitleDisplayMode(.inline)
            .toolbar {
                ToolbarItem(placement: .cancellationAction) {
                    Button("取消") { client.send("resume", [true]); dismiss() }
                }
                ToolbarItem(placement: .confirmationAction) {
                    Button("发送") { client.send("resume", [false]); dismiss() }
                        .disabled(files.isEmpty || !client.writable || !client.online)
                        .accessibilityIdentifier("attachments.send")
                }
            }
            .record("attachments")
        }
    }
}
