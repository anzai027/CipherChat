import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

SwitchDelegate {
    id:button
    required property var t
    required property string symbol
    property string hint:""
    Layout.fillWidth:true
    Layout.leftMargin:-10
    Layout.rightMargin:-10
    implicitHeight:Math.max(44,implicitContentHeight+12)
    leftPadding:10; rightPadding:62
    topPadding:6; bottomPadding:6
    hoverEnabled:true
    focusPolicy:Qt.StrongFocus
    Accessible.name:text
    Accessible.description:hint

    background:Rectangle {
        radius:button.t.corner
        color:button.enabled && button.down ? button.t.pressed :
              button.enabled && (button.hovered || button.visualFocus) ? button.t.wash : Qt.alpha(button.t.wash,0)
        border.color:button.visualFocus ? button.t.accent : Qt.alpha(button.t.accent,0)
        Behavior on color {
            enabled:!button.t.switching
            ColorAnimation { duration:button.t.hover; easing.type:button.t.curve }
        }
    }
    contentItem:RowLayout {
        spacing:12
        Glyph {
            Layout.preferredWidth:20; Layout.preferredHeight:20
            symbol:button.symbol
            tint:button.enabled && (button.hovered || button.visualFocus) ? button.t.accent : button.t.icon
        }
        ColumnLayout {
            Layout.fillWidth:true; spacing:3
            Label {
                text:button.text
                Layout.fillWidth:true
                textFormat:Text.PlainText
                wrapMode:Text.Wrap
                color:button.enabled ? button.t.ink : button.t.muted
                Accessible.ignored:true
            }
            Label {
                visible:!!text; text:button.hint
                Layout.fillWidth:true
                textFormat:Text.PlainText
                wrapMode:Text.Wrap
                font.pixelSize:button.t.caption
                color:button.t.muted
                Accessible.ignored:true
            }
        }
    }
    indicator:Rectangle {
        width:40; height:23; radius:12
        x:button.width-width-10
        y:Math.round((button.height-height)/2)
        property real level:button.checked ? 1 : 0
        color:Qt.tint(button.t.muted,Qt.alpha(button.t.solid,level))
        opacity:!button.enabled ? 0.64 : button.down ? 0.76 : 1
        Behavior on level { NumberAnimation { duration:button.t.select; easing.type:button.t.curve } }
        Rectangle {
            x:3+(parent.width-width-6)*button.visualPosition; y:3
            width:17; height:17; radius:9
            color:button.t.dark ? "#10332e" : "#ffffff"
            Behavior on x { enabled:!button.down; NumberAnimation { duration:button.t.select; easing.type:button.t.curve } }
        }
    }
}
