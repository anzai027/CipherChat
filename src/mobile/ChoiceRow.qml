import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ItemDelegate {
    id: row
    readonly property var ui: ApplicationWindow.window
    property var tone: ui.colors
    property string symbol: ""
    property string detail: ""
    property string tail: ""
    property bool danger: false
    property bool arrow: true
    property string face: ""
    property string badge: ""
    property bool online: false
    leftPadding: 16; rightPadding: 14
    topPadding: 9; bottomPadding: 9
    implicitHeight: Math.max(56,contentItem.implicitHeight+18)
    Accessible.name: text+(detail ? "，"+detail : "")
    focusPolicy: Qt.NoFocus
    background: Rectangle { color: row.down ? row.tone.pressed : "transparent"; radius: 15 }
    contentItem: RowLayout {
        spacing: 13
        Avatar {
            visible: !!row.face
            t: row.tone; name: row.text; key: row.face; glyph: row.badge
            online: row.online
            implicitWidth: 44
        }
        Glyph { visible: !!row.symbol && !row.face; symbol: row.symbol; tint: row.danger ? row.tone.danger : row.tone.accent; implicitWidth: 22; implicitHeight: 22 }
        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3
            Ink { text: row.text; size: 16; color: row.danger ? row.tone.danger : row.tone.ink; Layout.fillWidth: true; wrapMode: Text.Wrap }
            Ink { visible: !!text; text: row.detail; size: 13; color: row.tone.muted; Layout.fillWidth: true; wrapMode: Text.Wrap }
        }
        Ink { visible: !!text; text: row.tail; color: row.tone.accent; size: 13; Layout.maximumWidth: row.width*0.36 }
        Glyph { visible: row.arrow; symbol: "chevron-right"; tint: row.tone.muted; implicitWidth: 17; implicitHeight: 17 }
    }
}
