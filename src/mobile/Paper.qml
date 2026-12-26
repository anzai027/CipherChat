import QtQuick
import QtQuick.Controls.Basic

Rectangle {
    id:paper
    readonly property var ui:ApplicationWindow.window
    readonly property var tone:ui.colors
    property int style:ui.prefs.wallpaper
    color:tone.paper
    clip:true
    Image {
        width:parent.width*2;height:parent.height*2
        scale:0.5;transformOrigin:Item.TopLeft
        source:paper.style ? chat.art.wallpaper(paper.style,paper.tone.dark) : ""
        fillMode:Image.Tile
        opacity:paper.tone.dark ? 0.075 : 0.112
        smooth:true
    }
}
