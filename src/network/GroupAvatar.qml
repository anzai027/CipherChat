import QtQuick

Item {
    id: mosaic
    objectName:"groupBadge"
    required property var t
    required property var faces
    property string key: ""
    property string name: "群"
    property string glyph: ""
    property color rim: t.panel
    implicitWidth:40
    implicitHeight:implicitWidth
    readonly property bool custom: !!glyph || !!(t.art && t.art.revision>=0 && key && t.art.portrait(key))
    readonly property int count:custom || faces.length<2 ? 0 : Math.min(4,faces.length)
    scale: mouse.hovered ? 1.035 : 1
    Behavior on scale { NumberAnimation { duration:mosaic.t.hover; easing.type:mosaic.t.curve } }
    HoverHandler { id:mouse }
    Loader {
        active:mosaic.count===0
        anchors.fill:parent
        sourceComponent: Avatar { t:mosaic.t; reactive:false; key:mosaic.key; name:mosaic.name; glyph:mosaic.glyph }
    }
    Repeater {
        model:mosaic.count
        delegate:Rectangle {
            required property int index
            readonly property int n:mosaic.count
            readonly property var person:mosaic.faces[Math.floor(index*mosaic.faces.length/Math.max(1,n))] || ({})
            readonly property real unit:mosaic.width
            width:Math.round(unit*(n===2 ? 0.61 : n===3 ? 0.54 : 0.51))
            height:width
            x:(n===3 && index===0) ? (unit-width)/2 : (n===3 ? index===2 : index%2) ? unit-width : 0
            y:(n===2 && index===0) || (n===3 && index===0) || (n===4 && index<2) ? 0 : unit-height
            radius:width/2
            color:mosaic.rim
            antialiasing:true
            Avatar {
                t:mosaic.t
                anchors.fill:parent
                anchors.margins:0.8
                reactive:false
                tiny:true
                key:person.account ? "p/"+person.account : ""
                name:person.name || "?"
                glyph:person.avatar || ""
            }
        }
    }
}
