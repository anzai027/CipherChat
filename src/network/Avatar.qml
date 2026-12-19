import QtQuick
import QtQuick.Controls.Basic
Rectangle {
    required property var t
    property string name
    property string glyph
    width: 38; height: 38; radius: 13; color: t.wash
    Label { anchors.centerIn: parent; color: t.accent; font.bold: true; textFormat: Text.PlainText; text: parent.glyph || parent.name.slice(0,1).toUpperCase() }
}
