import QtQuick
import QtQuick.Controls.Basic

TextField {
    required property var t
    id: field
    implicitHeight: 40
    hoverEnabled:true
    selectByMouse:true
    Accessible.name:placeholderText
    leftPadding: 13
    rightPadding: 12
    color:t.ink
    placeholderTextColor:t.muted
    selectedTextColor:t.solidText
    selectionColor:t.accent
    background: Rectangle {
        radius:t.corner
        property real focusLevel:field.activeFocus ? 1 : 0
        color:Qt.tint(t.sunken,Qt.alpha(t.panel,focusLevel))
        border.color:field.activeFocus ? t.accent : field.hovered ? t.line : Qt.alpha(t.line,0)
        Behavior on border.color { ColorAnimation { duration:t.hover; easing.type:t.curve } }
        Behavior on focusLevel { NumberAnimation { duration:t.hover; easing.type:t.curve } }
    }
}
