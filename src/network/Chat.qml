import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    width: 540
    height: 480
    visible: true
    title: "CipherChat · " + nick
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        Label { text: "TLS 1.3 测试消息 · 尚未集成端到端加密" }
        Label { id: status; text: "正在连接…" }
        ComboBox { id: recipient; Layout.fillWidth: true }
        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            TextArea { id: history; readOnly: true; textFormat: TextEdit.PlainText; wrapMode: TextEdit.Wrap }
        }
        TextField { id: body; placeholderText: "测试消息"; Layout.fillWidth: true }
        Button {
            id: submit
            text: "发送"
            enabled: false
            onClicked: chat.send(recipient.currentText, body.text)
        }
    }
    Connections {
        target: chat
        function onOnline() { status.text = "已登录"; submit.enabled = true }
        function onUsers(names) { recipient.model = names.filter(name => name !== nick) }
        function onReceived(from, text) { history.append(from + "：" + text) }
        function onResult(id, accepted, reason) {
            history.append("#" + id + (accepted ? " 服务器已接受转发" : " 发送失败：" + reason))
        }
        function onStopped(reason) { status.text = "已断开：" + reason; submit.enabled = false }
    }
}
