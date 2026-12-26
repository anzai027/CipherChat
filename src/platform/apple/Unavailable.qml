import QtQuick
import QtQuick.Controls.Basic

ApplicationWindow {
    visible: true
    color: "#103f36"
    Column {
        anchors.centerIn: parent
        width: Math.min(380, parent.width-48)
        spacing: 20
        Label { text: "已停止启动"; color: "white"; font.bold: true; font.pixelSize: 26 }
        Label {
            width: parent.width
            color: "#dbf8ee"
            font.pixelSize: 17
            wrapMode: Text.Wrap
            text: "无法安全读取本机资料或启动加密连接。请先解锁设备，再用原账号、原应用标识和原签名工具覆盖安装。请勿删除应用。"
        }
    }
}
