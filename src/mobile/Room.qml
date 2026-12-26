import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Rectangle {
    id:room
    readonly property var ui:ApplicationWindow.window
    readonly property var t:ui.colors
    readonly property bool group:chat.groupSelected
    readonly property var person:group ? chat.group : chat.contact
    readonly property bool writable:ui.online && (group ? !!chat.group.canSend : ["verified","unverified"].includes(chat.trust))
    property string draftKey: ""
    property bool follow:true
    color:t.paper
    function latest() {
        follow=true
        Qt.callLater(function() {
            if (stream && room.follow && !chat.detached) {
                stream.forceLayout()
                stream.positionViewAtEnd()
            }
        })
    }
    function jump(index) {
        if(index<0 || index>=stream.count) return
        follow=false
        stream.positionViewAtIndex(index,ListView.Center)
        stream.currentIndex=index
        const post=stream.currentItem
        if (post) post.highlight()
    }
    function submit() {
        if (!writable || !message.text.trim()) return
        if (chat.send(message.text)) {
            if (!group) message.clear()
            latest()
        }
    }
    function switchTo() {
        if (draftKey===ui.current) return
        if (draftKey && message.text) ui.drafts.set(draftKey,message.text)
        draftKey=ui.current
        message.text=ui.drafts.get(draftKey)||""
        latest()
    }
    Component.onCompleted: switchTo()
    Component.onDestruction: {
        if (ui && !guard.locked && ui.session && draftKey) {
            if (message.text) ui.drafts.set(draftKey,message.text)
            else ui.drafts.delete(draftKey)
        }
    }
    Connections {
        target:room.ui
        function onCurrentChanged(){room.switchTo()}
        function onFocusMessage(){message.forceActiveFocus()}
    }
    Connections {
        target:chat
        function onGroupSent(id,text,ok) {
            if (ok && chat.peer===id && text===message.text) {message.clear();room.latest()}
        }
        function onLocated(index,id,author,offset,length) { Qt.callLater(()=>room.jump(index)) }
    }
    Paper { anchors.fill:parent }
    ColumnLayout {
        anchors.fill:parent;spacing:0
        Rectangle {
            Layout.fillWidth:true;implicitHeight:Math.max(64,bar.implicitHeight+8);color:room.t.panel
            RowLayout {
                id:bar;anchors.fill:parent;anchors.margins:4;spacing:6
                Hit { visible:!room.ui.wide;symbol:"back";label:"返回消息";onClicked:room.ui.home("chats") }
                Avatar { t:room.t;visible:!room.group;key:room.ui.current;name:chat.title;glyph:room.person.avatar||"";implicitWidth:40;online:!!room.person.online;TapHandler { onTapped:room.ui.navigate("info") } }
                GroupAvatar { t:room.t;visible:room.group;name:chat.title;key:room.ui.current;faces:chat.group.faces||[];glyph:room.person.avatar||"";implicitWidth:40;TapHandler { onTapped:room.ui.navigate("info") } }
                ColumnLayout {
                    Layout.fillWidth:true;spacing:1
                    Ink { text:chat.title;size:17;bold:true;Layout.fillWidth:true }
                    Ink {
                        text:!room.ui.online ? "重新连接中" : room.group ? (chat.group.members||[]).length+" 位成员" :
                              chat.trust==="changed" ? "身份已变化" : chat.contact.online ? "在线" : "离线"
                        color:chat.trust==="changed"?room.t.danger:(!room.group && chat.contact.online ? room.t.accent:room.t.muted);size:12;Layout.fillWidth:true
                    }
                    TapHandler { onTapped:room.ui.navigate("info") }
                }
                Hit { symbol:"ellipsis";label:"会话详情";onClicked:room.ui.navigate("info") }
            }
        }
        Hit {
            visible:!room.group && ["changed","new","unverified"].includes(chat.trust);Layout.fillWidth:true
            rounding:0;soft:true;danger:chat.trust==="changed";symbol:"shield-check"
            text:chat.trust==="changed" ? "身份已变化，暂停发送" : chat.trust==="new" ? "首次聊天，请先确认对方设备" : "核对安全号码"
            onClicked:room.ui.navigate("verify")
        }
        RowLayout {
            visible:room.group && !!chat.group.invited;Layout.alignment:Qt.AlignHCenter
            Hit { text:"拒绝";onClicked:chat.groupAction("decline") }
            Hit { text:"接受邀请";solid:true;onClicked:chat.groupAction("accept") }
        }
        ListView {
            id:stream
            add: Transition {
                enabled: !room.t.reduced && !chat.detached
                NumberAnimation { properties:"opacity";from:0;to:1;duration:room.t.appear }
            }
            Layout.fillWidth:true;Layout.fillHeight:true;clip:true
            topMargin:8;bottomMargin:10;spacing:3;model:chat.messages
            boundsBehavior:Flickable.StopAtBounds
            ScrollBar.vertical:ScrollBar {}
            currentIndex:-1
            onMovementStarted:room.follow=false
            onMovementEnded:room.follow=atYEnd && !chat.detached
            onCountChanged: if (room.follow && !chat.detached) room.latest()
            onHeightChanged: if (room.follow && !chat.detached) room.latest()
            header: Item {
                width:stream.width;height:chat.older ? 54:0
                Hit { visible:chat.older;anchors.centerIn:parent;text:"更早的消息";onClicked:{room.follow=false;chat.olderHistory()} }
            }
            delegate: Post {
                required property var entry
                width:stream.width
                dataRow:entry
                onJump:index=>room.jump(index)
            }
            Hit {
                anchors.right:parent.right;anchors.bottom:parent.bottom;anchors.margins:14
                visible:chat.detached || (!room.follow && !stream.atYEnd && !stream.moving)
                label:"回到最新消息";symbol:"down";solid:true;z:4
                onClicked:{ if (chat.detached) chat.latestHistory();room.latest() }
            }
        }
        Rectangle {
            visible:!!chat.fileStatus;Layout.fillWidth:true;implicitHeight:54;color:room.t.panel
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:14
                Ink { Layout.fillWidth:true;text:chat.fileStatus;size:13;wrapMode:Text.Wrap }
                Hit { visible:chat.fileRetry;text:"重试";onClicked:chat.retryFile() }
                Hit { text:chat.fileBusy||chat.fileRetry?"取消":"关闭";onClicked:chat.fileBusy||chat.fileRetry?chat.cancelFile():chat.dismissFile() }
            }
            Rectangle { anchors.bottom:parent.bottom;height:3;color:room.t.solid;width:Math.max(0,chat.fraction)*parent.width }
        }
        Rectangle {
            Layout.fillWidth:true;implicitHeight:Math.max(50,quote.implicitHeight+12);visible:!!chat.quote;color:room.t.panel
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:14
                Ink { id:quote;Layout.fillWidth:true;text:chat.recipientName+"  "+chat.quote;maximumLineCount:2;wrapMode:Text.Wrap;color:room.t.accent;size:14 }
                Hit { symbol:"x";label:"取消回复";onClicked:chat.quoteMessage("","") }
            }
        }
        Rectangle {
            Layout.fillWidth:true;implicitHeight:input.implicitHeight+12;color:room.t.panel
            Rectangle { width:parent.width;height:1/Screen.devicePixelRatio;color:room.t.line }
            RowLayout {
                id:input;anchors.left:parent.left;anchors.right:parent.right;anchors.margins:6;anchors.verticalCenter:parent.verticalCenter;spacing:4
                Hit { symbol:"paperclip";label:"附件";Layout.alignment:Qt.AlignBottom;enabled:room.writable && chat.attachments && !phone.busy && !chat.fileBusy && !chat.fileRetry
                    onClicked:room.ui.menu([["photo","选择图片",()=>phone.choose("image")],["file","选择文件",()=>phone.choose("file")]]) }
                ScrollView {
                    Layout.fillWidth:true;Layout.preferredHeight:Math.max(46,Math.min(message.contentHeight+23,Math.max(62,Math.min(128,room.height*0.33))))
                    clip:true
                    ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
                    ScrollBar.vertical.policy:ScrollBar.AlwaysOff
                    background:Rectangle { radius:22;color:room.t.sunken }
                    TextArea {
                        id:message
                        Keys.onReturnPressed: event=>{
                            event.accepted=event.modifiers===Qt.ControlModifier
                            if (event.accepted) room.submit()
                        }
                        placeholderText:room.writable?"输入消息":chat.trust==="new"?"请先确认设备":"暂时无法发送";readOnly:!room.writable
                        textFormat:TextEdit.PlainText
                        selectByMouse:true
                        color:room.t.ink;placeholderTextColor:room.t.muted
                        font.pixelSize:16*phone.scale;wrapMode:TextEdit.Wrap;leftPadding:14;rightPadding:14;topPadding:11;bottomPadding:11
                        background:null
                        inputMethodHints:Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                        Accessible.name:"输入消息"
                    }
                }
                Hit { symbol:"send";solid:true;label:"发送";Layout.alignment:Qt.AlignBottom;enabled:room.writable && !!message.text.trim() && chat.fitsMessage(message.text);onClicked:room.submit() }
            }
        }
    }
}
