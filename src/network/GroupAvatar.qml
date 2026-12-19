import QtQuick
import QtQuick.Controls.Basic
Rectangle {
    required property var t
    id: mosaic
    required property var faces
    width:38; height:38; radius:10; color:t.line
    readonly property int columns:faces.length>4 ? 3 : 2
    readonly property int lines:Math.ceil(faces.length/columns)
    Repeater {
        model:mosaic.faces
        delegate:Rectangle {
            required property var modelData
            required property int index
            readonly property int line:Math.floor(index/mosaic.columns)
            readonly property int count:Math.min(mosaic.columns,mosaic.faces.length-line*mosaic.columns)
            width:(mosaic.width-4)/mosaic.columns-1; height:width; radius:width/4
            x:(mosaic.width-count*(width+1))/2+index%mosaic.columns*(width+1)
            y:(mosaic.height-mosaic.lines*(height+1))/2+(mosaic.faces.length===3 ? 1-line : line)*(height+1)
            color:index%2 ? t.panel : t.wash
            Label { anchors.centerIn:parent; textFormat:Text.PlainText; color:t.accent; font.pixelSize:parent.width*0.74
                text:parent.modelData.avatar || (parent.modelData.name || "?").slice(0,1).toUpperCase() }
        }
    }
}
