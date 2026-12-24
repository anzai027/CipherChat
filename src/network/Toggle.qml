import QtQuick
import QtQuick.Controls.Basic

Switch {
    id:button
    required property var t
    implicitHeight:38
    implicitWidth:42
    hoverEnabled:true
    padding:0
    indicator:Rectangle {
        width:40; height:23; radius:12
        anchors.centerIn:parent
        color:button.checked ? button.t.solid : button.t.muted
        opacity:button.down ? 0.76 : button.hovered ? 0.9 : 1
        border.color:button.visualFocus ? button.t.ink : "transparent"
        Behavior on color { enabled:!button.t.switching; ColorAnimation { duration:button.t.select; easing.type:button.t.curve } }
        Rectangle {
            x:3+(parent.width-width-6)*button.visualPosition; y:3
            width:17; height:17; radius:9; color:button.t.dark ? "#10332e" : "#ffffff"
            Behavior on x { enabled:!button.down; NumberAnimation { duration:button.t.select; easing.type:button.t.curve } }
        }
    }
    contentItem:Item {}
}
