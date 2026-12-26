import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

Item {
    id: welcome
    readonly property var t: ApplicationWindow.window.colors
    readonly property bool split:width>=800 && height>=520 && phone.scale<1.55
    readonly property real band:split ? width*0.43 : height<510 ? 0 : Math.min(180,height*0.19)
    Rectangle {
        width:welcome.split ? welcome.band : welcome.width
        height:welcome.split ? welcome.height : welcome.band
        clip:true
        gradient:Gradient {
            GradientStop {position:0;color:welcome.t.wash}
            GradientStop {position:1;color:welcome.t.canvas}
        }
        Image {
            width:parent.width*2;height:parent.height*2
            scale:0.5;transformOrigin:Item.TopLeft
            source:chat.art.wallpaper(1,welcome.t.dark)
            fillMode:Image.Tile;opacity:welcome.t.dark?0.07:0.10
        }
        WelcomeSide { visible:welcome.split;anchors.fill:parent }
        RowLayout {
            visible:!welcome.split && welcome.band>0
            anchors.centerIn:parent
            width:Math.min(426,parent.width-48)
            spacing:14
            Brand { t:welcome.t;implicitWidth:54 }
            Ink { Layout.fillWidth:true;text:"CipherChat";size:Math.min(24,27/phone.scale);bold:true;color:welcome.t.accent }
        }
    }
    Connection {
        initial:true
        x:welcome.split ? welcome.band : 0
        y:welcome.split ? 0 : welcome.band
        width:welcome.width-x
        height:welcome.height-y
    }
}
