import QtQuick
import QtQuick.Controls.Basic

Button {
    required property var t
    id: button
    property bool primary: false
    property bool danger: false
    property bool quiet: false
    implicitWidth: Math.max(54, implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: t.button
    horizontalPadding: 14
    hoverEnabled: true
    font.weight:primary ? t.bold : Font.Normal
    scale: down ? 0.97 : 1
    opacity: enabled ? 1 : 0.52
    Behavior on scale { NumberAnimation { duration:t.press; easing.type:t.curve } }
    contentItem: Label {
        text:button.text
        textFormat:Text.PlainText
        color:button.primary ? t.solidText : button.danger ? t.danger : button.quiet ? t.accent : button.palette.buttonText
        horizontalAlignment:Text.AlignHCenter
        verticalAlignment:Text.AlignVCenter
        font:button.font
        elide:Text.ElideRight
    }
    background: Rectangle {
        radius:t.corner
        color:button.primary ? (button.down ? Qt.darker(t.solid,1.08) : t.solid) : button.down ? t.pressed : button.hovered ? t.wash : button.danger ? Qt.alpha(t.danger,0.10) : button.quiet ? "transparent" : t.sunken
        border.color: button.visualFocus ? t.accent : "transparent"
        opacity:button.primary && button.hovered ? 0.88 : 1
        Behavior on color { enabled:!t.switching; ColorAnimation { duration:button.down ? t.press : t.hover; easing.type:t.curve } }
    }
}
