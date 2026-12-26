import QtQuick
import QtQuick.Controls.Basic

Label {
    readonly property var ui: ApplicationWindow.window
    readonly property var tone: ui?.colors
    property real size: 15
    property bool bold: false
    color: tone ? tone.ink : palette.windowText
    font.family: tone ? tone.family : Qt.application.font.family
    font.pixelSize: Math.round(size*phone.scale)
    font.weight: bold ? Font.DemiBold : Font.Normal
    textFormat: Text.PlainText
    elide: Text.ElideRight
    verticalAlignment: Text.AlignVCenter
}
