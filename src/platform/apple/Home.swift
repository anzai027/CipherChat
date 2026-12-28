import SwiftUI

enum Place: String, Hashable, CaseIterable {
    case chats = "聊天", people = "联系人", settings = "设置"
    var symbol: String {
        switch self {
        case .chats: return "bubble.left.and.bubble.right"
        case .people: return "person.2"
        case .settings: return "gearshape"
        }
    }
}

enum Sheet: String, Identifiable {
    case add, group, profile, security, lock, details, verify, history, invite, rename, attachment, message
    var id: String { rawValue }
}

@MainActor @Observable
final class Route {
    var place = Place.chats
    var path = [String]()
    var sheet: Sheet?
    var inspector = false
    var find = false
    private(set) var viewport = Viewport()
    @ObservationIgnored private weak var previous: Viewport?

    // 新数据到达前只遮住原界面，不提前把空列表和新输入框装上去。
    func displayed(_ current: String) -> Viewport {
        if current != selection, let previous, previous.channel == current { return previous }
        return viewport
    }
    // 草稿按会话订阅，输入一个字只更新输入框和对应的侧栏行。
    @ObservationIgnored private var drafts = [String: Draft]()
    func draft(_ key: String) -> Draft {
        if let current = drafts[key] { return current }
        let value = Draft()
        drafts[key] = value
        return value
    }
    var selection: String { path.last ?? "" }
    @ObservationIgnored var pending: (account: String, epoch: Int)?
    func dismissed(using client: Client) {
        guard let requested = pending else { return }
        pending = nil
        // 等添加页收起，再核对登录和好友关系后跳到会话。
        guard sheet == nil, requested.epoch == client.epoch, client.active, client.signed,
              !client.gate.flag("locked"), client.online, !requested.account.isEmpty,
              client.friends.contains(where: { $0.str("account") == requested.account }) else { return }
        show("p/" + requested.account, using: client)
    }
    func show(_ value: String, using client: Client) {
        guard value.count > 2, client.online else { return }
        if sheet != nil { sheet = nil }
        if place != .chats { place = .chats }
        guard value != selection || client.key != value else { return }
#if targetEnvironment(simulator)
        Probe.opening(value)
#endif
        client.send("select", [String(value.dropFirst(2)), value.hasPrefix("g/")])
        if viewport.writing { viewport.writing = false }
        if viewport.channel == client.key { previous = viewport }
        viewport = Viewport(value)
        path = [value]
    }
    func step(_ delta: Int, using client: Client) {
        let rows = client.inbox
        guard !rows.isEmpty else { return }
        let index = rows.firstIndex { $0.id == selection } ?? (delta == 1 ? -1 : 0)
        show(rows[(index + delta + rows.count) % rows.count].id, using: client)
    }
}

struct ChatFocus {
    let route: Route
    let wide: Bool
    let session: Int
}

extension FocusedValues {
    @Entry var chatFocus: ChatFocus?
    @Entry var postDraft: (() -> Void)?
    @Entry var hideEditor: (() -> Void)?
}

// 命令只作用于当前窗口，锁定、预览和弹窗期间不转发。
struct ChatMenu: Commands {
    let client: Client
    @FocusedValue(\.chatFocus) private var focus
    @FocusedValue(\.postDraft) private var post
    @FocusedValue(\.hideEditor) private var hide

    var body: some Commands {
        CommandMenu("会话") {
            if let focus, focus.session == client.epoch, client.signed, client.active,
               !client.shielding, !client.gate.flag("locked"), client.preview == nil,
               focus.route.sheet == nil, focus.route.viewport.erase == nil, focus.route.viewport.retry == nil {
                let route = focus.route
                Button("查找会话") {
                    route.viewport.writing = false
                    route.place = .chats
                    if !focus.wide { route.path = [] }
                    route.find = true
                }.keyboardShortcut("f")
                Button("添加好友") { route.sheet = .add }.keyboardShortcut("n")
                Button("新建群聊") { route.sheet = .group }.keyboardShortcut("n", modifiers: [.command, .shift])
                Divider()
                Button("下一个会话") { route.step(1, using: client) }.keyboardShortcut(.downArrow, modifiers: [.option])
                Button("上一个会话") { route.step(-1, using: client) }.keyboardShortcut(.upArrow, modifiers: [.option])
                Button("发送消息") { post?() }.keyboardShortcut(.return, modifiers: .command).disabled(post == nil)
                Button("收起键盘") { hide?() }.keyboardShortcut(.escape, modifiers: []).disabled(hide == nil)
                Divider()
                Button("设置") { route.place = .settings }.keyboardShortcut(",")
                Button("锁定") { client.send("lock") }.keyboardShortcut("l").disabled(!client.gate.flag("enabled"))
            }
        }
    }
}

struct Home: View {
    @State private var route = Route()
    @State private var columns = NavigationSplitViewVisibility.all
    @Environment(Client.self) private var client
    @Environment(\.horizontalSizeClass) private var horizontal
    private var incoming: Int { client.requests.filter { $0.flag("incoming") }.count }
    private var unread: Int { client.threads.unread }

    var body: some View {
        GeometryReader { frame in
            let wide = UIDevice.current.userInterfaceIdiom == .pad && horizontal == .regular && frame.size.width >= 700
            Group {
                if wide {
                    split(frame.size.width)
                } else {
                    compact
                }
            }
            .environment(route)
            .onChange(of: wide) { _, split in
                if !split { route.inspector = false }
            }
            .focusedSceneValue(\.chatFocus, ChatFocus(route: route, wide: wide, session: client.epoch))
            .sheet(item: $route.sheet, onDismiss: { route.dismissed(using: client) }) { sheet in
                NavigationStack {
                    destination(sheet)
                        .navigationBarTitleDisplayMode(.inline)
                        .toolbar {
                            ToolbarItem(placement: .cancellationAction) {
                                Button([Sheet.group, .invite, .rename].contains(sheet) ? "取消" : "完成") { route.sheet = nil }
                            }
                        }
                        .overlay(alignment: .top) { Banner() }
                }.environment(route)
            }
            .onChange(of: client.created) { _, room in
                if !room.isEmpty { route.show("g/" + room, using: client); client.created = "" }
            }
        }
    }

    private var compact: some View {
        TabView(selection: $route.place) {
            Tab(Place.chats.rawValue, systemImage: Place.chats.symbol, value: Place.chats) {
                NavigationStack(path: $route.path) {
                    Inbox().navigationDestination(for: String.self) { key in
                        room(key).toolbar(.hidden, for: .tabBar)
                    }
                }
            }.badge(unread)
            Tab(Place.people.rawValue, systemImage: Place.people.symbol, value: Place.people) {
                NavigationStack { Directory() }
            }.badge(incoming)
            Tab(Place.settings.rawValue, systemImage: Place.settings.symbol, value: Place.settings) {
                NavigationStack { Settings() }
            }
        }
    }

    private func split(_ width: CGFloat) -> some View {
        NavigationSplitView(columnVisibility: $columns) {
            Group {
                switch route.place {
                case .chats: Inbox(wide: true)
                case .people: Directory()
                case .settings: Settings()
                }
            }
#if targetEnvironment(simulator)
            .safeAreaInset(edge: .bottom, spacing: 0) {
                if ProcessInfo.processInfo.environment["CIPHERCHAT_CASE"] == "tablet-drop" {
                    SampleDocument()
                }
            }
#endif
            .safeAreaInset(edge: .bottom, spacing: 0) {
                HStack(spacing: 0) {
                    ForEach(Place.allCases, id: \.self) { screen in
                        let count = screen == .people ? incoming : screen == .chats ? unread : 0
                        let selected = route.place == screen
                        Button { route.place = screen } label: {
                            VStack(spacing: 3) {
                                Image(systemName: screen.symbol).font(.title3)
                                    .symbolVariant(selected ? .fill : .none)
                                    .overlay(alignment: .topTrailing) {
                                        if count > 0 {
                                            Text(count > 99 ? "99+" : String(count))
                                                .font(.caption2.weight(.bold)).monospacedDigit()
                                                .padding(.horizontal, 5).frame(minWidth: 18, minHeight: 18)
                                                .foregroundStyle(.white).background(.red, in: Capsule())
                                                .fixedSize().offset(x: 14, y: -5).accessibilityHidden(true)
                                        }
                                    }
                                Text(screen.rawValue).font(.caption2.weight(selected ? .semibold : .regular))
                            }
                            .frame(maxWidth: .infinity, minHeight: 50)
                            .background(selected ? Color.jade.opacity(0.11) : Color.clear, in: Capsule())
                            .contentShape(Capsule())
                        }
                        .buttonStyle(.plain)
                        .foregroundStyle(selected ? Color.jade : .secondary)
                        .hoverEffect(.highlight)
                        .accessibilityValue(count > 0 ? "\(count) 项待查看" : "")
                        .accessibilityAddTraits(selected ? .isSelected : [])
                    }
                }.padding(8).background(.bar)
            }
            .navigationSplitViewColumnWidth(min: 278, ideal: min(348, width * 0.34), max: 420)
        } detail: {
            HStack(spacing: 0) {
                NavigationStack {
                    if route.selection.isEmpty {
                        ZStack {
                            Color(uiColor: .systemGroupedBackground).ignoresSafeArea()
                            Paper(style: client.device.int("wallpaper")).opacity(0.7).ignoresSafeArea()
                            VStack(spacing: 16) {
                                Brand(size: 72)
                                Text(client.inbox.isEmpty ? "CipherChat" : "选择一个会话")
                                    .font(.title2.weight(.semibold))
                                Text(client.inbox.isEmpty ? "你的消息和附件均采用端到端加密。" : "选择左侧的联系人或群聊，继续对话。")
                                    .foregroundStyle(.secondary).multilineTextAlignment(.center)
                                if !client.inbox.isEmpty {
                                    Button("发起对话", systemImage: "square.and.pencil") { route.sheet = .add }
                                        .buttonStyle(.bordered).controlSize(.large).padding(.top, 4)
                                }
                            }.frame(maxWidth: 330).padding(.horizontal, 28)
                        }
                    } else {
                        // 分栏只替换消息内容，保留 UIKit 列表和可复用的单元。
                        let ready = route.selection == client.key
                        let page = route.displayed(client.key)
                        Room(channel: page.channel, session: client.epoch, pane: width >= 1080, viewport: page)
                            .allowsHitTesting(ready)
                            .accessibilityHidden(!ready)
                            .opacity(ready ? 1 : 0)
                            .overlay { if !ready { waiting } }
                    }
                }
                if width >= 1080 && route.inspector && !route.selection.isEmpty && route.selection == client.key {
                    Divider()
                    NavigationStack {
                        Details().id(route.selection).navigationBarTitleDisplayMode(.inline)
                            .toolbar {
                                ToolbarItem(placement: .confirmationAction) {
                                    Button("完成") { route.inspector = false }
                                        .accessibilityIdentifier("inspector.done")
                                }
                            }
                    }
                    .frame(width: min(346, max(294, width * 0.252)))
                    .transition(.move(edge: .trailing).combined(with: .opacity))
                }
            }
            .onChange(of: width >= 1080) { _, wide in if !wide { route.inspector = false } }
            .onChange(of: route.selection) { _, id in if id.isEmpty { route.inspector = false } }
        }.navigationSplitViewStyle(.balanced)
    }

    @ViewBuilder private func room(_ key: String) -> some View {
        if key == client.key {
            Room(channel: key, session: client.epoch, pane: false, viewport: route.viewport).id(key)
        } else { waiting }
    }

    @ViewBuilder private var waiting: some View {
        if client.online {
            ProgressView("正在打开会话")
        } else {
            ContentUnavailableView("连接已中断", systemImage: "wifi.exclamationmark")
        }
    }

    @ViewBuilder private func destination(_ value: Sheet) -> some View {
        switch value {
        case .add: AddFriend()
        case .group, .invite, .rename: GroupEditor(mode: value)
        case .profile: Profile()
        case .security: Security()
        case .lock: LockSettings()
        case .details: Details()
        case .verify: Verification()
        case .history: History()
        case .attachment: Transfers()
        case .message: MessageInfo()
        }
    }
}
