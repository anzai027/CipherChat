import QtQuick

Window {
    width: 640
    height: 400
    minimumWidth: 320
    minimumHeight: 200
    visible: true
    title: qsTr("CipherChat")
    color: "#f4f6f5"

    Column {
        anchors.centerIn: parent
        width: parent.width - 48
        spacing: 8

        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: qsTr("CipherChat")
            color: "#19362e"
            font.pixelSize: 34
            font.bold: true
        }

        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("v0.0 · 应用启动验证")
            color: "#455952"
            font.pixelSize: 16
        }
    }
}
