import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Button {
    id: hit
    readonly property var ui: ApplicationWindow.window
    readonly property var tone: ui.colors
    property string symbol: ""
    property bool solid: false
    property bool soft: false
    property bool danger: false
    property bool iconOnly: !!symbol && !text
    property string label: text
    property real diameter: 48
    property real rounding: height/2
    property color tint: danger ? tone.danger : solid ? tone.solidText : tone.accent
    implicitWidth: iconOnly ? diameter : Math.max(56,contentItem.implicitWidth+32)
    implicitHeight: Math.max(diameter,contentItem.implicitHeight+14)
    Accessible.name: label
    focusPolicy: Qt.NoFocus
    padding: 0
    scale: down ? 0.94 : 1
    opacity: enabled ? 1 : 0.45
    Behavior on scale { NumberAnimation { duration:hit.tone.press; easing.type:Easing.OutCubic } }
    background: Rectangle {
        radius: hit.rounding
        color: hit.solid ? (hit.down ? Qt.darker(hit.tone.solid,1.1) : hit.tone.solid)
            : hit.down ? hit.tone.pressed : hit.soft ? hit.tone.wash : "transparent"
        antialiasing: true
    }
    contentItem: Item {
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 8
            Glyph {
                visible: !!hit.symbol
                anchors.verticalCenter: parent.verticalCenter
                symbol: hit.symbol; tint: hit.tint
                width: hit.iconOnly ? 23 : 20
                height: width
            }
            Ink {
                visible: !!hit.text
                text: hit.text; bold: true; size: 15; color: hit.tint
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }
}
