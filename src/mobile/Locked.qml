import QtQuick
import QtQuick.Controls.Basic

ApplicationWindow {
    visible: true
    Component.onCompleted: phone.appearance(2)
    Connections {
        target:phone
        function onBack() {
            if (Qt.inputMethod.visible || phone.available>0) Qt.inputMethod.hide()
            else phone.minimize()
        }
    }
    color: "#103f36"
    readonly property rect keyboard: Qt.inputMethod.keyboardRectangle
    readonly property real inset: Qt.platform.os==="ios" && Qt.inputMethod.visible && keyboard.width>=width*0.8
        && keyboard.y>0 && keyboard.y+keyboard.height>=height-2 ? height-keyboard.y : 0
    bottomPadding: Math.max(SafeArea.margins.bottom,inset,phone.available>0 ? Math.ceil(height-phone.available/Screen.devicePixelRatio) : 0)
    Unlock { anchors.fill: parent }
}
