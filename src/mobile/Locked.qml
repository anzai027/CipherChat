import QtQuick
import QtQuick.Controls.Basic

ApplicationWindow {
    visible: true
    color: "#103f36"
    bottomPadding: Math.max(SafeArea.margins.bottom,phone.available>0 ? Math.ceil(height-phone.available/Screen.devicePixelRatio) : 0)
    Unlock { anchors.fill: parent }
}
