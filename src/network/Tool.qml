import QtQuick
import QtQuick.Controls.Basic

Button {
    id: control
    required property string symbol
    required property var theme
    property bool primary: false
    property bool animate: true
    property bool rail: false
    property bool dismissed: false
    onPressed: dismissed=true
    onHoveredChanged: if (hovered) dismissed=false
    onVisualFocusChanged: if (visualFocus) dismissed=false
    property int size: 20
    property color tint: rail ? (checked || hovered ? "white" : theme.railInk) :
                         primary ? theme.solidText : enabled && (hovered || checked) ? theme.accent : theme.icon
    implicitWidth: theme.button
    implicitHeight: implicitWidth
    hoverEnabled: true
    Accessible.name: text
    opacity: enabled ? 1 : 0.48
    scale: down ? 0.94 : 1
    Behavior on scale { NumberAnimation { duration: control.theme.press; easing.type: control.theme.curve } }
    Behavior on tint { enabled:control.animate && !control.theme.switching; ColorAnimation { duration: control.theme.hover; easing.type: control.theme.curve } }
    ToolTip {
        parent: control
        visible: !control.dismissed && control.enabled && (control.hovered || control.visualFocus) && !control.down
        text: control.text
        delay: 500
        padding: 7
        horizontalPadding: 10
        background: Rectangle { color: control.theme.ink; radius: 7 }
        contentItem: Label { text: control.text; textFormat:Text.PlainText; color: control.theme.panel; font.pixelSize: control.theme.small }
    }
    contentItem: Item {
        Glyph {
            anchors.centerIn: parent
            width: control.size
            height: width
            symbol: control.symbol
            tint: control.tint
        }
    }
    background: Rectangle {
        radius: control.rail ? 13 : control.theme.corner
        border.color: control.visualFocus ? (control.rail ? control.theme.mint : control.theme.accent) : "transparent"
        color: control.rail ? (control.checked ? control.theme.railActive : control.hovered ? "#20ffffff" : "#00ffffff") :
               !control.enabled ? Qt.alpha(control.theme.over,0) : control.primary ? control.theme.solid : control.down ? control.theme.pressed :
               control.hovered || control.checked ? control.theme.over : Qt.alpha(control.theme.over,0)
        Behavior on color { enabled:control.animate && !control.theme.switching; ColorAnimation { duration: control.theme.hover; easing.type: control.theme.curve } }
    }
}
