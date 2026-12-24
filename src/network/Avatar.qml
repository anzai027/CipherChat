import QtQuick
import QtQuick.Controls.Basic

Item {
    id: face
    required property var t
    property string name
    property string glyph
    property string key: ""
    property bool online: false
    property color rim: t.panel
    readonly property bool tiny:width<28
    property bool reactive: true
    readonly property var badge: t.art ? t.art.badge(key,name,glyph) :
        ({text:glyph || name.slice(0,1).toUpperCase(), wide:false,tone:0})
    readonly property string photo: t.art && t.art.revision>=0 && key ? t.art.portrait(key) : ""
    implicitWidth: 40
    implicitHeight: implicitWidth
    scale: mouse.hovered && reactive ? 1.035 : 1
    Behavior on scale { NumberAnimation { duration:face.t.hover; easing.type:face.t.curve } }
    HoverHandler { id:mouse; enabled:face.reactive }
    Rectangle {
        id:disc
        anchors.fill:parent
        antialiasing:true
        radius:width/2
        visible:preview.status!==Image.Ready
        readonly property color hue: face.t.tones[face.badge.tone]
        // 软件后端使用纯色保持圆边平滑。
        color:hue
        gradient:GraphicsInfo.api===GraphicsInfo.Software ? null : shade
        Gradient {
            id:shade
            GradientStop { position:0; color:Qt.lighter(disc.hue,face.t.sheen) }
            GradientStop { position:1; color:Qt.darker(disc.hue,1.06) }
        }
        Label {
            anchors.centerIn:parent
            textFormat:Text.PlainText
            text:face.tiny && face.badge.mini ? face.badge.mini : face.badge.text
            font.pixelSize:Math.max(8,Math.round(face.width*(face.tiny ? 0.52 : face.badge.wide ? 0.334 : 0.434)))
            font.weight:Font.DemiBold
            font.family:face.t.family
            color:"#ffffff"
            Accessible.ignored:true
        }
    }
    Image {
        id:preview
        anchors.fill:parent
        source:face.photo
        fillMode:Image.PreserveAspectFit
        cache:true
        smooth:true
        mipmap:true
    }
    Rectangle {
        width:Math.round(Math.max(10,face.width*0.29))
        height:width
        anchors.bottom:parent.bottom
        anchors.right:parent.right
        color:face.t.online
        border.width:2
        border.color:face.rim
        radius:width/2
        antialiasing:true
        scale:face.online ? 1 : 0.5
        opacity:face.online ? 1 : 0
        Behavior on opacity { NumberAnimation { duration:face.t.select; easing.type:face.t.curve } }
        Behavior on scale { NumberAnimation { duration:face.t.select; easing.type:face.t.curve } }
    }
}
