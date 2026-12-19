import QtQuick
import QtQuick.Controls.Basic
AbstractButton {
    required property var t
    id: receipt
    required property string mark
    required property string explanation
    implicitWidth:27; implicitHeight:19
    Accessible.name:explanation
    ToolTip.visible:hovered || activeFocus
    ToolTip.text:explanation
    ToolTip.delay:250
    property color tint:mark==="read" ? (t.dark ? "#69ceff" : "#006cca") :
                        mark==="failed" || mark==="invalid" ? (t.dark ? "#ff9386" : "#b32c20") : (t.dark ? "#b4bebd" : "#606e72")
    Behavior on tint { ColorAnimation { duration:t.speed/2 } }
    onTintChanged: symbol.requestPaint()
    onMarkChanged: symbol.requestPaint()
    contentItem: Canvas {
        id:symbol
        onPaint:{
            const p=getContext("2d")
            p.reset()
            p.strokeStyle=receipt.tint
            p.lineWidth=1.9
            p.lineJoin="round"
            p.lineCap="round"
            const m=receipt.mark
            p.beginPath()
            if (m==="saved" || m==="read" || m==="double") {
                p.moveTo(4,12); p.lineTo(10,18); p.lineTo(21,6)
                if (m!=="saved") { p.moveTo(15,16); p.lineTo(17,18); p.lineTo(28,6) }
            } else {
                p.arc(16,12,8,0,Math.PI*2)
                if (m==="failed") { p.moveTo(16,8); p.lineTo(16,12); p.moveTo(16,16); p.lineTo(16,16.2) }
                else if (m==="invalid") { p.moveTo(10,18); p.lineTo(22,6) }
                else if (m==="unknown") {
                    p.moveTo(13,10); p.bezierCurveTo(13,5,23,8,16,13)
                    p.moveTo(16,16); p.lineTo(16,16.2)
                } else {
                    p.moveTo(16,7); p.lineTo(16,12); p.lineTo(20,14)
                    if (m==="expired") { p.moveTo(9,19); p.lineTo(23,5) }
                }
            }
            p.stroke()
        }
    }
}
