import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Column {
    id:post
    required property var dataRow
    required property var ui
    property bool mini:false
    readonly property var t:ui.colors
    readonly property var row:dataRow
    readonly property bool mine:!!row.mine
    readonly property bool photo:!!row.file && ["image/png","image/jpeg"].includes(row.media)
    readonly property bool thumb:photo && !!row.fileSource && (!!row.fileVerified || (mine && !!row.fileLocal))
    readonly property bool group:chat.groupSelected && !mine
    readonly property bool head:group && !!row.byline
    readonly property real maximum:Math.min(530,Math.floor(width*(group ? 0.76 : 0.82)))
    readonly property bool tight:!row.file && !row.reply && !head && !body.text.includes("\n") &&
                                   body.implicitWidth+meta.implicitWidth+36<=maximum
    property bool focused:false
    function highlight() { focused=true; clear.restart() }
    Timer { id:clear;interval:1150;onTriggered:post.focused=false }
    signal jump(int index)
    spacing:4
    topPadding:mini || row.joinedAbove ? 0 : 5

    function actions() {
        const entry=row
        const app=ui
        const peer=app.current
        let items=[]
        if (app.writable) items.push(["reply","回复",()=>{if (peer===app.current && app.writable) { chat.quoteMessage(entry.id,entry.body||"");app.compose() }}])
        items.push(["copy","复制",()=>phone.copy(entry.body||"")])
        if (entry.file) items.push(["download","保存文件",()=>{if(peer===app.current)phone.receive(entry.id,entry.body,false)}])
        if (app.writable && entry.retry) items.push(["sync","重试",()=>{if (peer===app.current && app.writable) chat.retry(entry.id)}])
        if (app.writable && entry.resend) items.push(["send","重新发送",()=>{if (peer===app.current && app.writable) chat.resend(entry.id,entry.version||0)}])
        if (entry.mine) items.push(["info","消息详情",()=>{if (peer===app.current) {chat.groupDetails(entry.id);app.navigate("receipt")}}])
        const stamp=entry.stamp ? Qt.formatTime(new Date(Number(entry.stamp)),"hh:mm") : entry.time||""
        const sender=app.archived && entry.sender===chat.peer ? app.recipient : entry.sender||app.recipient
        app.menu(items,(mine?"我":sender)+"  ·  "+stamp,entry.body||"")
    }
    Rectangle {
        visible:!!row.divider
        anchors.horizontalCenter:parent.horizontalCenter
        width:day.implicitWidth+26;height:day.implicitHeight+8;radius:height/2
        color:Qt.alpha(post.t.panel,0.9)
        Ink { id:day;anchors.centerIn:parent;text:row.divider||"";size:12;bold:true;color:post.t.muted }
    }
    RowLayout {
        visible:!!row.boundary;width:parent.width-40;anchors.horizontalCenter:parent.horizontalCenter;spacing:12
        Rectangle { Layout.fillWidth:true;implicitHeight:1;color:Qt.alpha(post.t.accent,0.23) }
        Ink { text:"未读消息";size:12;color:post.t.accent;bold:true }
        Rectangle { Layout.fillWidth:true;implicitHeight:1;color:Qt.alpha(post.t.accent,0.23) }
    }
    Rectangle {
        visible:post.mini
        x:post.mine ? post.width-width-12 : 12
        width:Math.min(post.width-24,line.implicitWidth+24)
        height:line.implicitHeight+4;radius:height/2
        color:post.mine ? post.t.sent : post.t.received
        Ink {
            id:line
            anchors.centerIn:parent;width:parent.width-24
            size:14;maximumLineCount:1
            text:!post.mini?"":(post.group?(post.row.sender||"群成员")+" · ":"")+
                (post.row.file?(post.photo?"图片 · ":"文件 · "):"")+(post.row.body||"").replace(/[\r\n]+/g," ")
        }
        TapHandler { onTapped:post.ui.blur() }
    }
    Item {
        visible:!post.mini
        width:post.width
        height:bubble.height
        Avatar {
            visible:post.group && !post.row.joinedBelow
            x:10;anchors.bottom:parent.bottom
            implicitWidth:31;t:post.t;rim:post.t.paper
            key:"p/"+(post.row.author||"");name:post.row.sender||"";glyph:post.row.avatar||""
        }
        Rectangle {
            id:bubble
            // 打开资料页时保持气泡尺寸，避免返回后列表跳动。
            readonly property real col:Math.max(body.implicitWidth, post.head?byline.implicitWidth:0,
                                                 post.row.reply?222:0,
                                                 post.row.file && !post.thumb?Math.max(226,80+146*phone.scale):0,
                                                 post.thumb?Math.min(242,Math.max(140,post.ui.height*0.43)):0)
            width:Math.min(post.maximum,Math.max(74,Math.ceil(col)+24+(post.tight?meta.implicitWidth+11:0)))
            x:post.mine ? post.width-width-12 : post.group ? 47 : 12
            height:content.implicitHeight+15+(post.tight?0:meta.implicitHeight+2)
            color:post.mine ? post.t.sent : post.t.received
            topLeftRadius:!post.mine && post.row.joinedAbove ? 5:17
            topRightRadius:post.mine && post.row.joinedAbove ? 5:17
            bottomLeftRadius:!post.mine ? (post.row.joinedBelow ? 5:9) : 17
            bottomRightRadius:post.mine ? (post.row.joinedBelow ? 5:9) : 17
            border.color:post.focused?post.t.accent:Qt.alpha(post.t.ink,0.055)
            border.width:post.focused?2:1/Screen.devicePixelRatio
            Column {
                id:content
                x:12;y:7;width:parent.width-24;spacing:5
                Ink {
                    id:byline;visible:post.head
                    width:parent.width;text:post.row.sender||"";bold:true;size:13;color:post.t.accent
                }
                Rectangle {
                    id:citation
                    visible:!!post.row.reply
                    width:parent.width;height:excerpt.implicitHeight+14;radius:8
                    color:Qt.alpha(post.t.accent,0.085)
                    Rectangle { x:0;width:3;radius:2;height:parent.height;color:post.t.quote }
                    Column {
                        id:excerpt
                        x:10;y:7;width:parent.width-17;spacing:2
                        Ink { width:parent.width;bold:true;size:13;color:post.t.quote;text:post.row.citation?.name||"引用消息" }
                        Ink { width:parent.width;size:13;color:post.t.muted;text:post.row.citation?.text||chat.reference(post.row.reply||"")||"原消息不在当前记录中";maximumLineCount:2;wrapMode:Text.Wrap }
                    }
                    TapHandler { enabled:!!post.row.citation;onTapped:post.jump(post.row.citation.index) }
                }
                Image {
                    id:photo
                    visible:post.thumb;source:post.thumb?post.row.fileSource:""
                    width:parent.width;height:sourceSize.width?Math.min(width*1.4,width*sourceSize.height/sourceSize.width):135
                    fillMode:Image.PreserveAspectFit;cache:false
                }
                RowLayout {
                    id:file;spacing:10
                    width:parent.width;visible:!!post.row.file && !post.thumb
                    Rectangle {
                        implicitWidth:42;implicitHeight:42;radius:15;color:Qt.alpha(post.t.accent,0.10)
                        Glyph { anchors.centerIn:parent;symbol:post.photo?"photo":"file";tint:post.t.accent;width:23;height:23 }
                    }
                    ColumnLayout {
                        spacing:2;Layout.fillWidth:true
                        Ink { text:post.row.body||"";size:15;bold:true;Layout.fillWidth:true;elide:Text.ElideMiddle }
                        Ink {
                            Layout.fillWidth:true;size:12;color:post.t.muted
                            text:post.t.sizeLabel(post.row.bytes)+(file.width<80+140*phone.scale?"\n":"  ·  ")+(post.photo?"预览":"保存")
                            wrapMode:Text.Wrap;elide:Text.ElideNone
                        }
                    }
                    Glyph { symbol:"download";tint:post.t.accent;implicitWidth:18;implicitHeight:18 }
                }
                Ink {
                    id:body
                    visible:!post.row.file
                    width:parent.width-(post.tight?meta.implicitWidth+11:0)
                    text:post.row.file?"":(post.row.body||"");size:16;wrapMode:Text.Wrap;elide:Text.ElideNone
                }
            }
            Row {
                id:meta
                anchors.right:parent.right;anchors.rightMargin:10;anchors.bottom:parent.bottom;anchors.bottomMargin:6;spacing:3
                Ink { text:post.row.stamp?Qt.formatTime(new Date(Number(post.row.stamp)),"hh:mm"):post.row.time||"";size:11;color:post.t.muted }
                MessageStatus { t:post.t;visible:post.mine;mark:post.row.mark||"";interactive:false;group:chat.groupSelected;implicitHeight:16;implicitWidth:18;anchors.verticalCenter:parent.verticalCenter }
            }
            TapHandler { acceptedDevices:PointerDevice.Mouse | PointerDevice.TouchPad | PointerDevice.Stylus;acceptedButtons:Qt.RightButton; onTapped:post.actions() }
            TapHandler {
                longPressThreshold:0.48
                onLongPressed:post.actions()
                onTapped:{
                    if (post.row.file) phone.receive(post.row.id,post.row.body,post.photo)
                }
            }
        }
    }
}
