import SwiftUI
import UIKit

final class Writer: UITextView {
    var submit: (() -> Void)?
    private lazy var shortcuts: [UIKeyCommand] = {
        let send = UIKeyCommand(input: "\r", modifierFlags: .command, action: #selector(sendNow(_:)))
        let cancel = UIKeyCommand(input: UIKeyCommand.inputEscape, modifierFlags: [], action: #selector(close))
        send.discoverabilityTitle = "发送消息"
        cancel.discoverabilityTitle = "收起键盘"
        send.wantsPriorityOverSystemBehavior = true
        cancel.wantsPriorityOverSystemBehavior = true
        return [send, cancel]
    }()

    override var keyCommands: [UIKeyCommand]? {
        // 保留系统编辑快捷键和输入法的选字操作。
        let original = super.keyCommands ?? []
        return markedTextRange == nil ? shortcuts + original : original
    }
    static func sending(_ key: UIKeyboardHIDUsage, flags: UIKeyModifierFlags, event: UIKeyModifierFlags = []) -> Bool {
        (key == .keyboardReturnOrEnter || key == .keypadEnter) &&
        flags.union(event).intersection([.command, .alternate, .control, .shift]) == .command
    }

    override func pressesBegan(_ presses: Set<UIPress>, with event: UIPressesEvent?) {
        // 有些键盘把组合键直接交给文本视图，保留普通回车和拼音选字。
        guard isFirstResponder, markedTextRange == nil else {
            super.pressesBegan(presses, with: event)
            return
        }
        let flags = event?.modifierFlags ?? []
        let keys = presses.lazy.filter { press in
            guard let key = press.key else { return true }
            return key.keyCode != .keyboardLeftGUI && key.keyCode != .keyboardRightGUI
        }
        guard keys.count == 1, let press = keys.first, let key = press.key else {
            super.pressesBegan(presses, with: event)
            return
        }
#if targetEnvironment(simulator)
        if key.keyCode == .keyboardReturnOrEnter || key.keyCode == .keypadEnter {
            Probe.record("shortcut", ["command": key.modifierFlags.contains(.command) ? 1 : 0,
                                      "modifier": flags.contains(.command) ? 1 : 0])
        }
#endif
        if Self.sending(key.keyCode, flags: key.modifierFlags, event: flags) {
            submit?()
        } else if key.keyCode == .keyboardEscape && key.modifierFlags.union(flags).isEmpty {
            close()
        } else {
            super.pressesBegan(presses, with: event)
            return
        }
        let rest = presses.subtracting([press])
        if !rest.isEmpty { super.pressesBegan(rest, with: event) }
    }

    @objc func sendNow(_ command: UIKeyCommand) {
        guard command.input == "\r", Self.sending(.keyboardReturnOrEnter, flags: command.modifierFlags), markedTextRange == nil else { return }
#if targetEnvironment(simulator)
        Probe.record("shortcut", ["menu": 1])
#endif
        submit?()
    }
    @objc private func close() { if markedTextRange == nil { resignFirstResponder() } }
}

struct Editor: UIViewRepresentable {
    @Binding var text: String
    @Binding var focus: Bool
    @Binding var composing: Bool
    let submit: () -> Void

    class Coordinator: NSObject, UITextViewDelegate {
        var editor: Editor
        init(_ editor: Editor) { self.editor = editor }
#if targetEnvironment(simulator)
        func textView(_ view: UITextView, shouldChangeTextIn range: NSRange, replacementText value: String) -> Bool {
            if value == "\n" || value == "\r" { Probe.record("shortcut", ["newline": 1]) }
            return true
        }
#endif
        func textViewDidChange(_ view: UITextView) {
            let marked = view.markedTextRange != nil
#if targetEnvironment(simulator)
            if marked { Probe.composing(view) }
#endif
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
        if view.markedTextRange == nil && !(view.text ?? "").utf8.elementsEqual(text.utf8) {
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
