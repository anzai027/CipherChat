import SwiftUI
import UIKit

struct Composer: View {
    @Environment(Client.self) private var client
    @Environment(Route.self) private var route
    var viewport: Viewport
    @State private var composing = false
    var key: String
    let allowed: () -> Bool
    private var draft: String { route.draft(key).text }
    private var excess: Int { route.draft(key).excess }
    private var canSend: Bool {
        allowed() && !route.draft(key).waiting && excess == 0 && !composing && client.active && route.selection == key &&
            client.key == key && client.writable &&
            !draft.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
    }
    var body: some View {
        @Bindable var viewport = viewport
        VStack(spacing: 4) {
            if excess > 0 && !composing {
                Label("消息超出 \(String(excess)) 字节，请分成几条发送。", systemImage: "exclamationmark.circle")
                    .font(.footnote).foregroundStyle(.red)
                    .frame(maxWidth: 850, alignment: .leading)
                    .padding(.horizontal, 14).padding(.top, 5)
                    .accessibilityIdentifier("chat.limit")
            }
            if !client.chat.str("quote").isEmpty {
                HStack {
                    RoundedRectangle(cornerRadius: 2).fill(Color.jade).frame(width: 3)
                    VStack(alignment: .leading) {
                        Text("回复").font(.caption.bold()).foregroundStyle(Color.jade)
                        Text(client.chat.str("quote")).font(.subheadline).lineLimit(2)
                    }
                    Spacer()
                    Button("取消回复", systemImage: "xmark.circle.fill") {
                        client.send("quote", ["", ""])
                        viewport.quoteID = ""
                    }.labelStyle(.iconOnly).foregroundStyle(.secondary).frame(width: 44, height: 44)
                }
                .fixedSize(horizontal: false, vertical: true).padding(.horizontal).padding(.top, 6)
            }
            HStack(alignment: .bottom, spacing: 6) {
                Menu {
                    Button("照片", systemImage: "photo.on.rectangle") { client.send("pick", ["image"]) }
                    Button("文件", systemImage: "folder") { client.send("pick", ["file"]) }
                } label: {
                    Image(systemName: "plus").font(.title3.weight(.medium))
                        .frame(width: 38, height: 38).background(.thinMaterial, in: Circle())
                        .frame(width: 44, height: 44).contentShape(Circle())
                }
                .accessibilityLabel("附件").accessibilityIdentifier("chat.attach")
                .disabled(!client.chat.flag("attachments") || client.device.flag("busy") ||
                          client.chat.flag("fileBusy") || client.chat.flag("fileRetry"))
                Editor(text: Binding(get: { route.draft(key).text }, set: { text in
                    route.draft(key).text = text
                    client.touch()
                }), focus: $viewport.writing, composing: $composing, submit: send)
                .padding(.vertical, 3)
                .background(alignment: .leading) {
                    if draft.isEmpty && !composing {
                        Text("输入消息").foregroundStyle(.tertiary).padding(.leading, 10).accessibilityHidden(true)
                    }
                }
                .background(Color(uiColor: .secondarySystemGroupedBackground), in: RoundedRectangle(cornerRadius: 20))
                .overlay(RoundedRectangle(cornerRadius: 20).stroke(Color(uiColor: .separator).opacity(0.38), lineWidth: 0.5))
                Button(action: send) {
                    Image(systemName: "arrow.up").font(.title3.weight(.semibold)).foregroundStyle(.white)
                        .frame(width: 38, height: 38)
                        .background(canSend ? Color.pine : Color(uiColor: .systemGray3), in: Circle())
                        .frame(width: 44, height: 44).contentShape(Circle())
                }
                .accessibilityLabel("发送").accessibilityIdentifier("chat.send").disabled(!canSend)
                .focusedSceneValue(\.postDraft, viewport.writing && canSend ? send : nil)
                .focusedSceneValue(\.hideEditor, viewport.writing && !composing && allowed() ? hide : nil)
            }
            .frame(maxWidth: 850)
            .padding(.horizontal, 7).padding(.vertical, 4)
        }.background(.bar)
    }
    private func hide() {
        if allowed() && !composing { viewport.writing = false }
    }
    private func send() {
        guard canSend else { return }
        guard let id = client.outbox.begin(route.draft(key), key: key) else { return }
#if targetEnvironment(simulator)
        Probe.record("shortcut", ["submit": 1])
#endif
        client.send("send", [draft, id])
    }
}
