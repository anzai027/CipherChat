import QtQuick
import QtQuick.Controls.Basic

TextField {
    id: field
    readonly property var ui: ApplicationWindow.window
    readonly property var tone: ui.colors
    property bool secret: false
    property string symbol: ""
    implicitHeight: Math.max(52,contentHeight+24)
    font.family: tone.family
    font.pixelSize: Math.round(16*phone.scale)
    leftPadding: symbol ? 48 : 16
    rightPadding: 16
    color: tone.ink
    placeholderTextColor: tone.muted
    selectionColor: tone.accent
    selectedTextColor: tone.solidText
    echoMode: secret ? TextInput.Password : TextInput.Normal
    inputMethodHints: Qt.ImhNoFullscreen | (secret ? Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhHiddenText : Qt.ImhNoAutoUppercase)
    selectByMouse: !secret
    maximumLength: secret ? 256 : 512
    Accessible.name: placeholderText
    background: Rectangle {
        radius: 16
        color: field.tone.panel
        border.color: field.activeFocus ? field.tone.solid : field.tone.line
        border.width: field.activeFocus ? 2 : 1
        Glyph {
            visible: !!field.symbol
            symbol: field.symbol
            tint: field.activeFocus ? field.tone.accent : field.tone.muted
            x: 16; anchors.verticalCenter: parent.verticalCenter
        }
    }
}
