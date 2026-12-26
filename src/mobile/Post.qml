import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Column {
    id:post
    required property var dataRow
    readonly property var ui:ApplicationWindow.window
    readonly property var t:ui.colors
    readonly property var row:dataRow
    readonly property bool mine:!!row.mine
    readonly property bool portrait: chat.groupSelected && !mine
    readonly property bool image:!!row.file && ["image/png","image/jpeg"].includes(row.media)
    function actions() {
        const entry=row
        let items=[["reply","回复",()=>chat.quoteMessage(entry.id,entry.body||"")],["copy","复制",()=>phone.copy(entry.body||"")]]
        if (entry.file) items.push(["download","保存文件",()=>phone.receive(entry.id,entry.body,false)])
        if (entry.retry) items.push(["sync","重试",()=>chat.retry(entry.id)])
        if (entry.resend) items.push(["send","重新发送",()=>chat.resend(entry.id,entry.version||0)])
        if (entry.mine) items.push(["info","消息详情",()=>{chat.groupDetails(entry.id);post.ui.navigate("receipt")}])
        ui.menu(items)
    }
    spacing:4
    Ink {
        visible:!!text;anchors.horizontalCenter:parent.horizontalCenter
        text:row.divider||"";leftPadding:12;rightPadding:12;topPadding:4;bottomPadding:4;size:12;color:post.t.muted
        background:Rectangle {radius:height/2;color:post.t.panel;opacity:0.91}
    }
    Ink { visible:!!row.boundary;anchors.horizontalCenter:parent.horizontalCenter;text:"未读消息";size:12;color:post.t.accent }
    Rectangle {
        width:Math.min(510,post.width*(post.portrait ? 0.76 : 0.80),Math.max(104,body.implicitWidth+28))
        x:post.mine ? post.width-width-14 : post.portrait ? 54 : 14
        Avatar {
            visible:post.portrait && !!post.row.byline
            x:-42;y:1;implicitWidth:34
            t:post.t;key:"p/"+(post.row.author||"");name:post.row.sender||""
        }
        height:body.implicitHeight+18
        color:post.mine ? post.t.sent : post.t.received;radius:17
        ColumnLayout {
            id:body;x:14;y:9;width:parent.width-28;spacing:4
            Ink { visible:chat.groupSelected && !post.mine && !!row.byline;text:row.sender||"";bold:true;size:13;color:post.t.accent;Layout.fillWidth:true }
            Ink { visible:!!row.reply;text:row.reference || chat.reference(row.reply||"");color:post.t.muted;size:13;Layout.fillWidth:true;maximumLineCount:2;wrapMode:Text.Wrap }
            Image { visible:!!row.fileSource;source:row.fileSource||"";Layout.preferredWidth:188;Layout.preferredHeight:135;Layout.fillWidth:true;fillMode:Image.PreserveAspectFit;cache:false }
            Ink { text:(row.file ? (post.image?"图片 · ":"文件 · "):"")+(row.body||"");size:16;wrapMode:Text.Wrap;Layout.fillWidth:true }
            RowLayout {
                Layout.alignment:Qt.AlignRight;spacing:4
                Ink { text:row.stamp ? Qt.formatTime(new Date(Number(row.stamp)),"hh:mm") : row.time||"";size:11;color:post.t.muted }
                MessageStatus { t:post.t;visible:post.mine;mark:row.mark||"";interactive:false;group:chat.groupSelected;implicitHeight:15;implicitWidth:18 }
            }
        }
        TapHandler { acceptedButtons:Qt.RightButton; onTapped:post.actions() }
        TapHandler {
            onLongPressed:post.actions()
            onTapped:{
                if (post.image) phone.receive(row.id,row.body,true)
                else if (row.file) phone.receive(row.id,row.body,false)
            }
        }
    }
}
