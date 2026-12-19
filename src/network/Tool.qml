import QtQuick
import QtQuick.Controls.Basic
Button {
    id: control
    required property string symbol
    required property var theme
    property bool primary: false
    implicitWidth: 36; implicitHeight: 36
    hoverEnabled: true
    Accessible.name: text
    ToolTip.visible: hovered || visualFocus
    ToolTip.text: text
    ToolTip.delay: 420
    opacity: enabled ? 1 : 0.48
    contentItem: Item {
        Glyph { anchors.centerIn: parent; symbol: control.symbol; tint: primary ? theme.panel : theme.ink }
    }
    background: Rectangle {
        radius: theme.corner
        border.color: control.visualFocus ? theme.accent : "transparent"
        color: control.primary ? theme.accent : control.down ? theme.line :
               control.hovered || control.checked ? theme.panel : "transparent"
        scale: control.down ? 0.93 : 1
        Behavior on scale { NumberAnimation { duration: control.theme.speed/2 } }
        Behavior on color { ColorAnimation { duration: control.theme.speed/2 } }
    }
}
