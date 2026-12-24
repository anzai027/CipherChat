import QtQuick
import QtQuick.Controls.Basic

AbstractButton {
    id: receipt
    required property var t
    required property string mark
    required property string explanation
    objectName:"receipt"
    implicitWidth:21
    implicitHeight:20
    hoverEnabled:true
    Accessible.name:explanation
    ToolTip.visible:hovered || visualFocus
    ToolTip.text:explanation
    ToolTip.delay:250
    readonly property bool trouble:["failed","invalid","expired"].includes(mark)
    property color tint:mark==="read" ? t.read : trouble ? t.danger : mark==="unknown" ? t.warning : t.muted
    Behavior on tint { ColorAnimation { duration:receipt.t.select; easing.type:receipt.t.curve } }
    contentItem: Glyph {
        symbol:({"saved":"tick","double":"ticks","read":"ticks","failed":"alert","invalid":"invalid",
                 "unknown":"unknown","expired":"expired","sending":"clock"})[receipt.mark] || "unknown"
        tint:receipt.tint
        scale:receipt.down ? 0.88 : receipt.hovered || receipt.visualFocus ? 1.1 : 1
        Behavior on scale { NumberAnimation { duration:receipt.t.press; easing.type:receipt.t.curve } }
    }
}
