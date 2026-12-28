import SwiftUI
import UIKit

extension Color {
    static let jade = Color(uiColor: UIColor { traits in
        traits.userInterfaceStyle == .dark ? UIColor(red: 0.37, green: 0.88, blue: 0.7, alpha: 1) :
            UIColor(red: 0.02, green: 0.44, blue: 0.33, alpha: 1)
    })
    static let pine = Color(red: 0.04, green: 0.35, blue: 0.27)
}

struct Brand: View {
    var size: CGFloat = 76
    var body: some View {
        ZStack {
            RoundedRectangle(cornerRadius: 16, style: .continuous)
                .fill(LinearGradient(colors: [.init(red: 0.11, green: 0.54, blue: 0.4), .pine], startPoint: .topLeading, endPoint: .bottomTrailing))
            Path { p in
                p.move(to: .init(x: 32, y: 11))
                p.addCurve(to: .init(x: 17, y: 46), control1: .init(x: 5, y: 11), control2: .init(x: 4, y: 39))
                p.addLine(to: .init(x: 14, y: 55))
                p.addLine(to: .init(x: 28, y: 50))
                p.addCurve(to: .init(x: 32, y: 11), control1: .init(x: 62, y: 54), control2: .init(x: 61, y: 11))
                p.closeSubpath()
                var eye = Path()
                eye.addArc(center: .init(x: 33.4, y: 30.5), radius: 10, startAngle: .radians(-0.85), endAngle: .radians(0.85), clockwise: true)
                p.addPath(eye)
            }
            .stroke(Color(red: 0.8, green: 1, blue: 0.89), style: .init(lineWidth: 5, lineCap: .round, lineJoin: .round))
        }
        .frame(width: 64, height: 64)
        .scaleEffect(size / 64)
        .frame(width: size, height: size)
        .accessibilityHidden(true)
    }
}

@main
struct CipherChatApp: App {
    @State private var client = Client()
    @Environment(\.scenePhase) private var scene
    var body: some Scene {
        WindowGroup {
            Root().environment(client)
                .tint(.jade)
                .preferredColorScheme(client.device.int("theme") == 1 ? .light : client.device.int("theme") == 2 ? .dark : nil)
                .onChange(of: scene, initial: true) { _, phase in
                    client.connect()
                    client.focus(phase)
                }
                .onReceive(NotificationCenter.default.publisher(for: UIApplication.didReceiveMemoryWarningNotification)) { _ in
                    client.purge()
                }
                .onReceive(NotificationCenter.default.publisher(for: UIApplication.protectedDataWillBecomeUnavailableNotification)) { _ in
                    client.focus(.background)
                }
                .onReceive(NotificationCenter.default.publisher(for: UIApplication.protectedDataDidBecomeAvailableNotification)) { _ in
                    if scene == .active { client.focus(.active) }
                }
        }
        .commands { ChatMenu(client: client) }
    }
}

struct Installation: View {
    @Environment(Client.self) private var client
    @State private var opened = false
    private var record: Bool? { client.failure.isEmpty ? client.existing : nil }
    private var status: String {
        switch record {
        case .some(true): return "已读到原有安装记录"
        case .some(false): return "本次启动新建了安装记录"
        case nil: return "未能确认原有安装记录"
        }
    }
    private var hint: String {
        switch record {
        case .some(true): return "本次启动用钥匙串中的密钥打开了已有记录。更新后还请核对原账号、安全号码和聊天历史。"
        case .some(false): return "首次安装时这是正常的。如果刚刚覆盖安装，请先核对原图标、应用标识和签名团队，暂时不要重新注册或换机。"
        case nil: return "请保留原应用。解锁设备，核对安装所用的账号、团队和应用标识，再尝试打开。"
        }
    }
    private var build: String { Bundle.main.object(forInfoDictionaryKey: "CFBundleVersion") as? String ?? "未知" }
    private var version: String { Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? "未知" }
    private var tablet: Bool { UIDevice.current.userInterfaceIdiom == .pad }
    private var system: String { (tablet ? "iPadOS " : "iOS ") + UIDevice.current.systemVersion }

    var body: some View {
        Button {
            opened = true
        } label: {
            Label("安装与续签", systemImage: "info.circle")
        }
        .accessibilityIdentifier("installation.open")
        .sheet(isPresented: $opened) {
            NavigationStack {
                Form {
                    Section {
                        VStack(spacing: 8) {
                            Brand(size: 60).padding(.bottom, 5)
                            Text("CipherChat").font(.title2.bold())
                            Text("版本 \(version) · 构建 \(build)")
                                .font(.subheadline).foregroundStyle(.secondary)
                                .accessibilityIdentifier("installation.version")
                        }.frame(maxWidth: .infinity).padding(.vertical, 10)
                    }.listRowBackground(Color.clear)
                    Section {
                        LabeledContent("系统", value: system)
                        VStack(alignment: .leading, spacing: 5) {
                            Text("应用标识")
                            Text(Bundle.main.bundleIdentifier ?? "未知")
                                .font(.callout.monospaced()).foregroundStyle(.secondary)
                                .textSelection(.enabled).fixedSize(horizontal: false, vertical: true)
                                .accessibilityIdentifier("installation.identifier")
                        }
                    } footer: {
                        Text("这里显示当前安装包的标识。即使标识相同，换签名团队也可能无法读取原来的钥匙串。")
                    }
                    Section {
                        HStack(alignment: .firstTextBaseline) {
                            Image(systemName: record == true ? "checkmark.shield" : "info.circle")
                                .foregroundStyle(Color.jade).accessibilityHidden(true)
                            Text(status).accessibilityIdentifier("installation.record")
                        }
                    } header: {
                        Text("本机资料")
                    } footer: {
                        Text(hint)
                    }
                    Section("个人签名") {
                        Label("查看侧载工具中的到期时间，提前用原工具、原 Apple 账号和同一团队原位续签。", systemImage: "calendar")
                        Label("续签后核对原有安全号码和历史。若出现两个图标或找不到旧资料，请保留原应用，先别卸载或重新注册。", systemImage: "lock.shield")
                    }
                    Section("设备和账号") {
                        Text("换网络不会更换设备身份。iPhone 和 iPad 需要分别使用独立的聊天账号。")
                    }
                }
                .navigationTitle("安装与续签")
                .navigationBarTitleDisplayMode(.inline)
                .toolbar {
                    ToolbarItem(placement: .confirmationAction) {
                        Button("完成") { opened = false }.accessibilityIdentifier("installation.close")
                    }
                }
            }
        }
    }
}

struct Root: View {
    @Environment(Client.self) private var client
    var body: some View {
        Group {
            if !client.failure.isEmpty {
                ContentUnavailableView {
                    Label("本机资料受保护", systemImage: "lock.shield")
                } description: {
                    Text(client.failure)
                } actions: {
                    Installation()
                }
            } else if !client.ready {
                ProgressView("正在打开本机资料")
            } else if client.shielding {
                Color(uiColor: .systemBackground).ignoresSafeArea()
                    .overlay { Image(systemName: "lock.fill").font(.largeTitle).foregroundStyle(Color.jade) }
            } else if client.gate.flag("locked") {
                Unlock().record("lock")
            } else if !client.signed {
                Login().id(client.epoch)
            } else {
                Home().id(client.epoch)
            }
        }
        .overlay(alignment: .top) { Banner() }
        .background(Activity(touch: client.touch))
    }
}

struct Banner: View {
    @Environment(Client.self) private var client
    var body: some View {
        if !client.alert.isEmpty && client.active {
            Text(client.alert).font(.callout.weight(.medium))
                .padding(.horizontal, 16).padding(.vertical, 12)
                .background(.regularMaterial, in: RoundedRectangle(cornerRadius: 20))
                .shadow(color: .black.opacity(0.12), radius: 8, y: 3)
                .padding(.horizontal).onTapGesture { client.alert = "" }
                .accessibilityAddTraits(.isStaticText)
        }
    }
}

private struct Activity: UIViewRepresentable {
    let touch: () -> Void
    final class Tap: UIGestureRecognizer {
        var action: (() -> Void)?
        override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent) { action?(); state = .failed }
        override func pressesBegan(_ presses: Set<UIPress>, with event: UIPressesEvent) { action?(); state = .failed }
        override func canPrevent(_ preventedGestureRecognizer: UIGestureRecognizer) -> Bool { false }
        override func canBePrevented(by preventingGestureRecognizer: UIGestureRecognizer) -> Bool { false }
    }
    final class Host: UIView {
        let tap = Tap(target: nil, action: nil)
        override func didMoveToWindow() {
            super.didMoveToWindow()
            tap.view?.removeGestureRecognizer(tap)
            tap.cancelsTouchesInView = false
            tap.delaysTouchesEnded = false
            window?.addGestureRecognizer(tap)
        }
    }
    func makeUIView(context: Context) -> Host { Host() }
    func updateUIView(_ view: Host, context: Context) { view.tap.action = touch }
    static func dismantleUIView(_ view: Host, coordinator: ()) {
        view.tap.view?.removeGestureRecognizer(view.tap)
    }
}

extension View {
    @ViewBuilder func record(_ name: String) -> some View {
#if targetEnvironment(simulator)
        self.onGeometryChange(for: CGSize.self) { $0.size } action: { size in
            guard ProcessInfo.processInfo.environment["CIPHERCHAT_CASE"] != nil,
                  size.width > 0, size.height > 0 else { return }
            let path = URL.documentsDirectory.appending(path: "Checks/view-" + name)
            let text = "\(ProcessInfo.processInfo.processIdentifier) \(Int(size.width)) \(Int(size.height))"
            DispatchQueue.global().async { try? text.write(to: path, atomically: true, encoding: .utf8) }
        }
#else
        self
#endif
    }
}
