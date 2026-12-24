import QtQuick
import QtQuick.Controls.Basic

Rectangle {
    id: bubble
    objectName:"messageBubble"
    required property var t
    required property var note
    required property bool group
    required property bool accounts
    required property real limit
    property alias editor:words
    property string quote
    property bool animate:false
    Component.onCompleted:animate=true
    signal delivery()
    signal preview()
    readonly property bool mine:!!note.mine
    readonly property bool file:!!note.file
    readonly property bool photo:file && !!note.fileVerified && !!note.filePreview
    readonly property bool error:mine && ["invalid","failed","unknown","expired"].includes(note.mark)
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
    readonly property bool inlineTime:!file && !error && words.text.indexOf("\n")===-1 &&
        natural+space<=limit-2*padding
    readonly property real preferred:Math.max(42,natural+(inlineTime ? space : 0),
        header ? Math.min(260,measure.advanceWidth(note.sender || "")+6) : 0,quote ? 246 : 0,error ? 212 : 0)
    width:Math.min(limit,file ? (photo ? 272 : 310) : preferred+2*padding)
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
            color:Qt.alpha(bubble.t.accent,bubble.t.dark ? 0.11 : 0.075)
            radius:6
            Rectangle { height:parent.height; width:3; radius:1.5; color:bubble.t.accent }
            Label {
                id:snippet
                x:9; y:5; width:parent.width-16
                textFormat:Text.PlainText
                font.pixelSize:bubble.t.caption
                color:bubble.t.accent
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
            height:active ? Math.round(width*156/248)+4 : 0
            sourceComponent:AbstractButton {
                objectName:"openImage"
                Accessible.name:"查看已认证图片"
                hoverEnabled:true
                opacity:down ? 0.82 : hovered ? 0.92 : 1
                Behavior on opacity { NumberAnimation { duration:bubble.t.hover; easing.type:bubble.t.curve } }
                contentItem:Image {
                    source:bubble.photo ? bubble.note.filePreview : ""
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
            height:Math.max(bubble.indent ? 40 : 0,words.height+(bubble.file ? info.height+3 : 0))
            Loader {
                active:bubble.indent>0
                width:37; height:37
                anchors.verticalCenter:parent.verticalCenter
                sourceComponent:Rectangle {
                    radius:10
                    color:Qt.alpha(bubble.t.accent,0.13)
                    Glyph {
                        anchors.centerIn:parent
                        width:21; height:21
                        symbol:String(bubble.note.media).startsWith("image/") ? "photo" : "file"
                        tint:bubble.t.accent
                    }
                }
            }
            TextEdit {
                id:words
                objectName:"messageBody"
                x:bubble.indent
                width:Math.max(1,parent.width-x-(bubble.inlineTime ? bubble.space : 0))
                readOnly:true
                activeFocusOnTab:false
                selectByMouse:true
                text:bubble.note.body || ""
                textFormat:TextEdit.PlainText
                wrapMode:TextEdit.Wrap
                color:bubble.t.ink
                selectionColor:bubble.t.accent
                selectedTextColor:bubble.t.solidText
                font.family:bubble.t.family
                font.pixelSize:bubble.file ? bubble.t.body : bubble.t.message
                font.weight:bubble.file ? bubble.t.bold : Font.Normal
            }
            Label {
                id:info
                visible:bubble.file
                x:bubble.indent
                y:words.height+3
                width:words.width
                wrapMode:Text.Wrap
                font.pixelSize:bubble.t.small
                color:bubble.t.muted
                textFormat:Text.PlainText
                text:bubble.file ? Qt.locale().formattedDataSize(bubble.note.bytes)+" · "+
                    ({"application/pdf":"PDF 文件","image/png":"PNG 图片","image/jpeg":"JPEG 图片",
                      "image/webp":"WebP 图片","text/plain":"文本文档"}[bubble.note.media] || bubble.note.media)+
                    (bubble.note.fileVerified ? " · 已认证保存" : "") : ""
            }
        }
        Item { visible:!bubble.inlineTime; width:parent.width; height:17 }
        Label {
            visible:bubble.mine && (!bubble.accounts || bubble.error) && !!text
            text:bubble.note.status || ""
            width:parent.width
            font.pixelSize:bubble.t.small
            textFormat:Text.PlainText
            color:bubble.error ? (bubble.note.mark==="unknown" ? bubble.t.warning : bubble.t.danger) : bubble.t.muted
            wrapMode:Text.Wrap
        }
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
            visible:bubble.mine && bubble.accounts
            animate:bubble.animate && !bubble.t.reduced
            mark:bubble.note.mark || "sending"
            explanation:bubble.note.status || "正在发送"
            onClicked:if (bubble.group) bubble.delivery(); else ToolTip.show(explanation,2500)
        }
    }
}
