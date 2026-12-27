import SwiftUI
import UIKit

private final class Writer: UITextView {
    var submit: (() -> Void)?
    override var keyCommands: [UIKeyCommand]? {
        [
            UIKeyCommand(input: "\r", modifierFlags: .command, action: #selector(sendNow)),
            UIKeyCommand(input: UIKeyCommand.inputEscape, modifierFlags: [], action: #selector(close))
        ]
    }
    @objc private func sendNow() { if markedTextRange == nil { submit?() } }
    @objc private func close() { resignFirstResponder() }
}

private struct Editor: UIViewRepresentable {
    @Binding var text: String
    @Binding var focus: Bool
    @Binding var composing: Bool
    let submit: () -> Void

    class Coordinator: NSObject, UITextViewDelegate {
        var editor: Editor
        init(_ editor: Editor) { self.editor = editor }
        func textViewDidChange(_ view: UITextView) {
            let marked = view.markedTextRange != nil
            if editor.composing != marked { editor.composing = marked }
            // 拼音选字期间不回写 UITextView，保留系统标记文本和候选栏。
            if !marked { editor.text = view.text }
            view.invalidateIntrinsicContentSize()
        }
        func textViewDidChangeSelection(_ view: UITextView) {
            if editor.composing && view.markedTextRange == nil { textViewDidChange(view) }
        }
        func textViewDidBeginEditing(_ textView: UITextView) { editor.focus = true }
        func textViewDidEndEditing(_ textView: UITextView) {
            textViewDidChange(textView)
            editor.focus = false
        }
    }

    func makeCoordinator() -> Coordinator { Coordinator(self) }
    func makeUIView(context: Context) -> Writer {
        let view = Writer()
        view.backgroundColor = .clear
        view.textContainerInset = UIEdgeInsets(top: 8, left: 10, bottom: 8, right: 10)
        view.textContainer.lineFragmentPadding = 0
        view.font = .preferredFont(forTextStyle: .body)
        view.adjustsFontForContentSizeCategory = true
        view.returnKeyType = .default
        view.keyboardDismissMode = .interactive
        view.tintColor = .ink
        view.isScrollEnabled = false
        view.accessibilityIdentifier = "chat.input"
        view.accessibilityLabel = "输入消息"
        view.delegate = context.coordinator
        view.setContentCompressionResistancePriority(.defaultLow, for: .horizontal)
        return view
    }

    func updateUIView(_ view: Writer, context: Context) {
        context.coordinator.editor = self
        view.submit = submit
        if view.markedTextRange == nil && view.text != text {
            view.text = text
            view.invalidateIntrinsicContentSize()
        }
        if focus && !view.isFirstResponder, view.window != nil { view.becomeFirstResponder() }
        if !focus && view.isFirstResponder && view.markedTextRange == nil { view.resignFirstResponder() }
    }

    func sizeThatFits(_ proposal: ProposedViewSize, uiView view: Writer, context: Context) -> CGSize? {
        guard let width = proposal.width, width > 0 else { return nil }
        let height = view.sizeThatFits(CGSize(width: width, height: .greatestFiniteMagnitude)).height
        let maximum = min(164, max(68, (view.window?.bounds.height ?? 800) * 0.19))
        if view.isScrollEnabled != (height > maximum) { view.isScrollEnabled = height > maximum }
        return CGSize(width: width, height: min(maximum, max(38, ceil(height))))
    }
}

struct Composer: View {
    @Environment(Client.self) private var client
    @Environment(Route.self) private var route
    var viewport: Viewport
    @State private var composing = false
    var key: String
    private var draft: String { route.drafts[key] ?? "" }
    private var waiting: Bool { route.pending.values.contains { $0.key == key } }
    private var canSend: Bool {
        !waiting && !composing && client.key == key && client.writable &&
            !draft.trimmingCharacters(in: .whitespacesAndNewlines).isEmpty
    }
    var body: some View {
        @Bindable var viewport = viewport
        VStack(spacing: 4) {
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
                    }.labelStyle(.iconOnly).foregroundStyle(.secondary).frame(width: 38, height: 38)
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
                }
                .accessibilityLabel("附件")
                .disabled(!client.chat.flag("attachments") || client.device.flag("busy") ||
                          client.chat.flag("fileBusy") || client.chat.flag("fileRetry"))
                Editor(text: Binding(get: { route.drafts[key] ?? "" }, set: { text in
                    if text.isEmpty { route.drafts[key] = nil } else { route.drafts[key] = text }
                    client.touch()
                }), focus: $viewport.writing, composing: $composing, submit: send)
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
                }
                .accessibilityLabel("发送").accessibilityIdentifier("chat.send").disabled(!canSend)
            }
            .padding(.horizontal, 10).padding(.vertical, 7)
        }.background(.bar)
    }
    private func send() {
        guard canSend else { return }
        guard draft.utf8.count <= 8192 else { client.notify("消息太长，请分成几条发送"); return }
        let id = UUID().uuidString
        route.pending[id] = (key, draft)
        client.send("send", [draft, id])
    }
}
