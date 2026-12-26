import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Rectangle {
    color: "#103f36"
    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(parent.width-48,340)
        spacing: 18
        Theme { id: theme; dark: true }
        Brand { t: theme; Layout.alignment: Qt.AlignHCenter; implicitWidth: 64 }
        Label { text: "CipherChat 已锁定"; color: "white"; font.pixelSize: 22; font.bold: true; Layout.alignment: Qt.AlignHCenter }
        TextField {
            id: secret
            Layout.fillWidth: true
            implicitHeight: 54
            font.pixelSize: 17
            leftPadding: 16
            color: "#102725"
            placeholderText: "应用锁口令"
            placeholderTextColor: "#57706a"
            echoMode: TextInput.Password
            inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhHiddenText
            onAccepted: unlock.clicked()
            background: Rectangle { radius: 16; color: "#f5fffd" }
        }
        Button {
            visible: Qt.platform.os==="ios" && guard.enrolled
            text: "使用面容或触控 ID"
            Layout.fillWidth: true
            implicitHeight: 48
            onClicked: { secret.clear(); guard.face() }
        }
        Label { Layout.fillWidth: true; visible: !!text; text: guard.warning; color: "#ffd6ce"; wrapMode: Text.Wrap; textFormat: Text.PlainText }
        Button {
            id: unlock
            text: "解锁"
            Layout.fillWidth: true
            implicitHeight: 52
            background: Rectangle { radius: 26; color: unlock.down ? "#83d9b6" : "#b5f9d9" }
            contentItem: Label { text: unlock.text; color: "#11382d"; font.pixelSize: 17; font.bold: true; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
            onClicked: { const value=secret.text; secret.clear(); guard.unlock(value) }
        }
    }
}
