import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

Item {
    id: side
    readonly property var t: ApplicationWindow.window.colors
    ColumnLayout {
        width:Math.min(342,side.width-64)
        anchors.centerIn:parent
        spacing:18
        Brand { t:side.t;implicitWidth:76 }
        Ink { Layout.fillWidth:true;text:"CipherChat";size:32;bold:true;color:side.t.accent }
        Ink {
            Layout.fillWidth:true;size:17;wrapMode:Text.Wrap;color:side.t.ink
            text:phone.host ? "用这台设备绑定的账号登录，继续你的加密会话。" :
                             "先连接服务器，再登录或创建账号。"
        }
        Rectangle { Layout.fillWidth:true;implicitHeight:1;color:side.t.line;Layout.topMargin:9 }
        RowLayout {
            Layout.fillWidth:true;spacing:10
            Glyph { symbol:"shield-check";tint:side.t.accent;implicitWidth:21;implicitHeight:21;Layout.alignment:Qt.AlignTop }
            Ink {
                Layout.fillWidth:true;size:14;wrapMode:Text.Wrap;color:side.t.muted
                text:"每个账号只绑定一台设备。聊天记录加密保存在本机。"
            }
        }
    }
}
