import QtQuick
import QtQuick.Shapes

// 按正式标志 B 的 64 单位路径绘制。
Rectangle {
    id:mark
    required property var t
    implicitWidth:36
    implicitHeight:implicitWidth
    radius:width/4
    color:t.brand
    antialiasing:true
    Shape {
        width:64; height:64
        scale:Math.min(mark.width,mark.height)/64
        anchors.centerIn:parent
        preferredRendererType:Shape.CurveRenderer
        ShapePath {
            fillColor:"transparent"
            strokeColor:mark.t.mint
            strokeWidth:5
            capStyle:ShapePath.RoundCap
            joinStyle:ShapePath.RoundJoin
            PathSvg { path:"M32 11C5 11 4 39 17 46L14 55L28 50C62 54 61 11 32 11Z M40 23A10 10 0 1 0 40 38" }
        }
    }
}
