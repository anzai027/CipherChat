import QtQuick
import QtQuick.Controls.Basic

Label {
    readonly property var ui: ApplicationWindow.window
    readonly property var tone: ui.colors
    property real size: 15
    property bool bold: false
    color: tone.ink
    font.family: tone.family
    font.pixelSize: Math.round(size*phone.scale)
    font.weight: bold ? Font.DemiBold : Font.Normal
    textFormat: Text.PlainText
    elide: Text.ElideRight
    verticalAlignment: Text.AlignVCenter
}
