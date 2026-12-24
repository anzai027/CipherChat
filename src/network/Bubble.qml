import QtQuick
import QtQuick.Controls.Basic

Rectangle {
    id: bubble
    objectName:"messageBubble"
    required property var t
    required property var note
    required property bool group
    required property real limit
    property alias editor:words
    property string quote
    property bool animate:false
    property bool canSave:false
    Component.onCompleted:animate=true
    signal preview()
    signal save()
    readonly property bool mine:!!note.mine
    readonly property bool file:!!note.file
    readonly property bool photo:file && !!note.fileSource && (!!note.fileVerified || (mine && !!note.fileLocal))
    readonly property bool header:group && !mine && !!note.byline
    readonly property int padding:12
    readonly property int indent:file && !photo ? 46 : 0
    readonly property real extent:width-padding*2
    readonly property real space:Math.ceil(stamp.implicitWidth)+11
    FontMetrics { id:measure; font:words.font }
    readonly property real natural:{
        if (file || words.text.length>256) return limit
        let width=0
        for (const line of words.text.split("\n")) width=Math.max(width,measure.advanceWidth(line))
        return Math.ceil(width)+4
    }
    readonly property int meta:file ? Math.ceil(info.implicitWidth)+3 : 0
    readonly property int filename:file ? Math.ceil(words.implicitWidth)+4 : 0
    readonly property real thumbnail:photo && note.fileSize ?
        Math.max(note.fileSize.width,Math.min(204,Math.max(meta,filename)),158) : 248
    readonly property bool inlineTime:file ? meta+space<=extent-indent :
        words.text.indexOf("\n")===-1 && natural+space<=limit-2*padding
    readonly property real preferred:Math.max(42,natural+(inlineTime ? space : 0),
        header ? Math.min(260,measure.advanceWidth(note.sender || "")+6) : 0,quote ? 246 : 0)
    readonly property int documentWidth:Math.min(328,Math.max(216,Math.max(meta+space,filename)+indent+2*padding))
    width:Math.min(limit,file ? (photo ? thumbnail+padding*2 : documentWidth) : preferred+2*padding)
    height:inside.implicitHeight+15
    color:mine ? t.sent : t.received
    radius:t.bubble
    topLeftRadius: !mine && note.joinedAbove ? 5 : radius
    topRightRadius: mine && note.joinedAbove ? 5 : radius
    bottomLeftRadius: mine ? radius : note.joinedBelow ? 5 : 3
    bottomRightRadius: !mine ? radius : note.joinedBelow ? 5 : 3
    antialiasing:true

    Column {
        id:inside
        x:bubble.padding
        y:7
        width:bubble.extent
        spacing:3
        Label {
            id:name
            visible:bubble.header
            width:parent.width
            textFormat:Text.PlainText
            text:bubble.header ? bubble.note.sender || "" : ""
            color:bubble.header && bubble.t.art ?
                bubble.t.names[bubble.t.art.badge("p/"+bubble.note.author,text,"").tone] : bubble.t.accent
            font.pixelSize:bubble.t.caption
            font.weight:bubble.t.bold
            elide:Text.ElideRight
        }
        Rectangle {
            visible:!!bubble.quote
            width:parent.width
            height:snippet.implicitHeight+10
            color:Qt.alpha(bubble.t.accent,bubble.t.tint)
            radius:6
            Rectangle { height:parent.height; width:3; radius:1.5; color:bubble.t.accent }
            Label {
                id:snippet
                x:9; y:5; width:parent.width-16
                textFormat:Text.PlainText
                font.pixelSize:bubble.t.caption
                color:bubble.t.quote
                text:bubble.quote
                wrapMode:Text.Wrap
                maximumLineCount:2
                elide:Text.ElideRight
            }
        }
        Loader {
            active:bubble.photo
            visible:active
            width:parent.width
            height:active ? Math.min(156,Math.round(width*(bubble.note.fileSize ?
                bubble.note.fileSize.height/bubble.note.fileSize.width : 156/248)))+4 : 0
            sourceComponent:AbstractButton {
                objectName:"openImage"
                Accessible.name:"查看图片"
                hoverEnabled:true
                opacity:down ? 0.82 : hovered ? 0.92 : 1
                Behavior on opacity { NumberAnimation { duration:bubble.t.hover; easing.type:bubble.t.curve } }
                contentItem:Image {
                    source:bubble.photo ? bubble.note.fileSource : ""
                    fillMode:Image.PreserveAspectFit
                    cache:false
                    smooth:true
                }
                onClicked:bubble.preview()
            }
        }
        Item {
            id:main
            width:parent.width
            height:Math.max(bubble.indent ? 40 : 0,words.height+(bubble.file ?
                Math.max(info.height,bubble.inlineTime ? stamp.height : 0)+3 : 0))
            Loader {
                active:bubble.indent>0
                width:37; height:37
                anchors.verticalCenter:parent.verticalCenter
                sourceComponent:Tool {
                    id:exporter
                    objectName:"saveFileIcon"; theme:bubble.t; size:21
                    readonly property bool incoming:!bubble.mine && !bubble.note.fileVerified
                    enabled:bubble.canSave
                    text:incoming ? "保存到本机" : "另存为"
                    Accessible.description:bubble.note.body || ""
                    symbol:enabled && (incoming || hovered || visualFocus) ? "download" :
                        String(bubble.note.media).startsWith("image/") ? "photo" : "file"
                    tint:enabled && (hovered || visualFocus) ? bubble.t.solidText : bubble.t.accent
                    background:Rectangle {
                        radius:12
                        border.color:exporter.visualFocus ? bubble.t.ink : "transparent"
                        color:exporter.enabled && (exporter.hovered || exporter.visualFocus) ?
                            bubble.t.solid : Qt.alpha(bubble.t.accent,0.13)
                        Behavior on color { enabled:!bubble.t.switching; ColorAnimation { duration:bubble.t.hover; easing.type:bubble.t.curve } }
                    }
                    onClicked:bubble.save()
                }
            }
            TextEdit {
                id:words
                objectName:"messageBody"
                x:bubble.indent
                width:{
                    const room=Math.max(1,parent.width-x)
                    if (!bubble.file) return Math.max(1,room-(bubble.inlineTime ? bubble.space : 0))
                    // 长文件名平均分行，给后缀留出位置。
                    const lines=Math.max(1,Math.ceil(bubble.filename/room))
                    return lines===1 ? room : Math.min(room,Math.ceil(bubble.filename/lines)+12)
                }
                readOnly:true
                activeFocusOnTab:false
                selectByMouse:true
                text:bubble.note.body || ""
                textFormat:TextEdit.PlainText
                wrapMode:bubble.file ? TextEdit.WrapAnywhere : TextEdit.Wrap
                color:bubble.t.ink
                selectionColor:bubble.t.accent
                selectedTextColor:bubble.t.solidText
                font.family:bubble.t.family
                font.pixelSize:bubble.file ? bubble.t.body : bubble.t.message
                font.weight:bubble.file ? bubble.t.bold : Font.Normal
            }
            Label {
                id:info; objectName:"fileMeta"
                visible:bubble.file
                x:bubble.indent
                y:words.height+3+(bubble.inlineTime ? Math.round((main.height-words.height-3-height)/2) : 0)
                width:Math.max(1,parent.width-x-(bubble.file && bubble.inlineTime ? bubble.space : 0))
                wrapMode:Text.Wrap
                font.pixelSize:bubble.t.small
                color:bubble.note.fileVerified ? bubble.t.accent : bubble.t.muted
                textFormat:Text.PlainText
                text:bubble.file ? bubble.t.sizeLabel(bubble.note.bytes)+" · "+
                    ({"application/pdf":"PDF 文件","image/png":"PNG 图片","image/jpeg":"JPEG 图片",
                      "image/webp":"WebP 图片","text/plain":"文本文档"}[bubble.note.media] || "文件")+
                    (bubble.note.fileVerified ? " · 已保存到本机" : "") : ""
            }
        }
        Item { visible:!bubble.inlineTime; width:parent.width; height:17 }
    }
    Row {
        id:stamp
        objectName:"messageStamp"
        x:bubble.width-bubble.padding-width
        y:inside.y+main.y+main.height+(bubble.inlineTime ? -height+1 : 2)
        spacing:3
        Label {
            text:bubble.note.time ? bubble.note.time.split(" ").pop().slice(0,5) : ""
            font.pixelSize:bubble.t.small
            color:bubble.t.muted
            anchors.verticalCenter:parent.verticalCenter
        }
        MessageStatus {
            t:bubble.t
            visible:bubble.mine
            animate:bubble.animate && !bubble.t.reduced
            mark:bubble.note.mark || "sending"
            attachment:bubble.file
            group:bubble.group
        }
    }
}
