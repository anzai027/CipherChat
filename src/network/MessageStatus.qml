import QtQuick
import QtQuick.Controls.Basic

AbstractButton {
    id: receipt
    required property var t
    required property string mark
    required property string explanation
    property bool animate:true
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
    Behavior on tint { enabled:receipt.animate; ColorAnimation { duration:receipt.t.select; easing.type:receipt.t.curve } }
    property string previous:""
    onMarkChanged:{
        if (animate && ["saved","sending"].includes(previous) && ["double","read"].includes(mark)) grow.restart()
        previous=mark
    }
    onAnimateChanged:if (!animate) { grow.stop(); second.opacity=1 }
    NumberAnimation {
        id:grow; target:second; property:"opacity"; from:0.08; to:1; duration:receipt.t.select; easing.type:receipt.t.curve
    }
    contentItem: Item {
        scale:receipt.down ? 0.88 : receipt.hovered || receipt.visualFocus ? 1.1 : 1
        Behavior on scale { NumberAnimation { duration:receipt.t.press; easing.type:receipt.t.curve } }
        Glyph {
            anchors.fill:parent
            symbol:({"saved":"first","double":"first","read":"first","failed":"alert","invalid":"invalid",
                     "unknown":"unknown","expired":"expired","sending":"clock"})[receipt.mark] || "unknown"
            tint:receipt.tint
        }
        Glyph {
            anchors.fill:parent
            id:second
            objectName:"secondTick"
            symbol:"second"
            tint:receipt.tint
            visible:receipt.mark==="double" || receipt.mark==="read"
            scale:0.76+0.24*opacity
        }
    }
}
