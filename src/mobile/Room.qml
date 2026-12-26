import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Rectangle {
    id:room
    objectName:"mobileRoom"
    readonly property var ui:ApplicationWindow.window
    readonly property var t:ui.colors
    readonly property bool group:chat.groupSelected
    readonly property bool compact:height<220 && (phone.available>0 || ui.inset>0)
    readonly property bool mini:compact && height<Math.max(114,78+phone.scale*28)
    readonly property bool progress:phone.pending || !!chat.fileStatus
    readonly property bool check:!group && !ui.archived && ["changed","new","unverified"].includes(chat.trust)
    readonly property var person:group ? chat.group : chat.contact
    readonly property string handle:group?"":ui.handle(person)
    readonly property bool invited:group && !!chat.group.invited
    readonly property bool alone:group && !!chat.group.joined && (chat.group.members||[]).length<2
    readonly property bool limited:group && !invited && !alone && !chat.group.canSend
    readonly property string reason:{
        if (!limited) return ""
        if (person.dissolved) return "群聊已解散"
        if (person.joined) return "暂停发送，请检查成员设备"
        const me=chat.profile.account
        if (me && person.target===me) {
            if (person.action==="cancel") return "邀请已撤回"
            if (person.action==="remove") return "你已被移出群聊"
        }
        if (me && person.actor===me) {
            if (person.action==="decline") return "已拒绝邀请"
            if (person.action==="leave") return "你已退出群聊"
        }
        return "你当前不在群内"
    }
    readonly property bool writable:ui.writable
    property string draftKey: ""
    property bool follow:true
    color:t.paper
    function align() {
        if (!stream || !visible || !follow || chat.detached || stream.moving) return
        stream.forceLayout()
        stream.positionViewAtEnd()
    }
    function latest() {
        follow=true
        Qt.callLater(align)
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
    function remember() {
        if (ui && !guard.locked && ui.session && draftKey) {
            if (message.text) ui.drafts.set(draftKey,message.text)
            else ui.drafts.delete(draftKey)
        }
    }
    function switchTo() {
        if (draftKey===ui.current) return
        remember()
        draftKey=ui.current
        message.text=ui.drafts.get(draftKey)||""
        ui.drafts.delete(draftKey)
        latest()
    }
    Component.onCompleted: switchTo()
    Component.onDestruction: remember()
    Connections {
        target:room.ui
        function onCurrentChanged(){room.switchTo()}
        function onCompose() {
            if (room.writable) { message.forceActiveFocus();Qt.inputMethod.show() }
        }
    }
    Connections {
        target:chat
        function onGroupSent(id,text,ok) {
            if (ok && room.group && chat.peer===id && text===message.text) {message.clear();room.latest()}
        }
        function onLocated(index,id,author,offset,length) { Qt.callLater(()=>room.jump(index)) }
    }
    Paper { anchors.fill:parent }
    ColumnLayout {
        anchors.fill:parent;spacing:0
        Rectangle {
            Layout.fillWidth:true;implicitHeight:Math.max(64,bar.implicitHeight+8);color:room.t.panel
            visible:!room.compact
            RowLayout {
                id:bar;anchors.fill:parent;anchors.margins:4;spacing:6
                Hit { visible:!room.ui.wide;symbol:"back";label:"返回消息";onClicked:room.ui.home("chats") }
                Avatar { t:room.t;visible:!room.group;key:room.ui.current;name:room.ui.recipient;glyph:room.person.avatar||"";implicitWidth:40;online:!!room.person.online;TapHandler { onTapped:room.ui.navigate("info") } }
                GroupAvatar { t:room.t;visible:room.group;name:chat.title;key:room.ui.current;faces:chat.group.faces||[];glyph:room.person.avatar||"";implicitWidth:40;TapHandler { onTapped:room.ui.navigate("info") } }
                ColumnLayout {
                    Layout.fillWidth:true;spacing:1
                    Ink { text:room.ui.recipient;size:17;bold:true;Layout.fillWidth:true }
                    Ink {
                        text:!room.ui.online ? "重新连接中" : room.group ? (chat.group.dissolved?"只读记录":(chat.group.members||[]).length+" 位成员") :
                              room.ui.archived ? "已非好友" : (chat.trust==="changed" ? "身份已变化" : chat.contact.online ? "在线" : "离线")+(room.handle?"  ·  "+room.handle:"")
                        elide:Text.ElideMiddle
                        color:chat.trust==="changed"?room.t.danger:(!room.group && chat.contact.online ? room.t.accent:room.t.muted);size:12;Layout.fillWidth:true
                    }
                    TapHandler { onTapped:room.ui.navigate("info") }
                }
                Hit { symbol:"ellipsis";label:"会话详情";onClicked:room.ui.navigate("info") }
            }
        }
        Hit {
            visible:room.check && !(room.mini && chat.trust==="unverified");Layout.fillWidth:true
            rounding:0;soft:true;danger:chat.trust==="changed";symbol:"shield-check"
            text:chat.trust==="changed" ? "身份已变化，暂停发送" : chat.trust==="new" ? "首次聊天，请先确认对方设备" : "核对安全号码"
            onClicked:room.ui.navigate("verify")
        }
        ChoiceRow {
            visible:room.limited && room.ui.online
            Layout.fillWidth:true;symbol:chat.group.joined?"shield-check":"users";danger:!!chat.group.joined
            text:room.reason
            onClicked:room.ui.navigate("info")
            background:Rectangle { color:room.t.panel }
        }
        ListView {
            id:stream
            objectName:"mobileMessages"
            Layout.fillWidth:true;Layout.fillHeight:true;clip:true
            topMargin:room.compact?2:8;spacing:3;model:chat.messages
            // 让滚动定位把底部留白计算在列表内。
            footer: Item { width:stream.width;height:room.mini?1:room.compact?3:10 }
            boundsBehavior:Flickable.StopAtBounds
            add: Transition {
                enabled: !room.t.reduced && !chat.detached
                NumberAnimation { property:"opacity";from:0;to:1;duration:room.t.appear;easing.type:Easing.OutCubic }
                NumberAnimation { property:"scale";from:0.97;to:1;duration:room.t.appear;easing.type:Easing.OutCubic }
            }
            ScrollBar.vertical:ScrollBar {}
            currentIndex:-1
            onMovementStarted:room.follow=false
            onMovementEnded:room.follow=atYEnd && !chat.detached
            // 只跟随原本停在底部的人，保留手动翻阅的位置。
            onVisibleChanged: if (visible && room.follow) Qt.callLater(room.align)
            onCountChanged: if (room.follow) Qt.callLater(room.align)
            onHeightChanged: if (room.follow) Qt.callLater(room.align)
            onContentHeightChanged: if (room.follow && !atYEnd) Qt.callLater(room.align)
            header: Item {
                width:stream.width;height:chat.older ? 54:0
                Hit { visible:chat.older;anchors.centerIn:parent;text:"更早的消息";onClicked:{room.follow=false;chat.olderHistory()} }
            }
            delegate: Post {
                required property var entry
                ui:room.ui
                mini:room.mini
                width:stream.width
                dataRow:entry
                onJump:index=>room.jump(index)
            }
            Pane {
                anchors.centerIn:parent
                visible:room.invited || room.alone || (!stream.count && !room.limited && !chat.detached)
                padding:18
                width:Math.min(parent.width-36,340)
                height:Math.min(parent.height-8,card.implicitHeight+36)
                background:Rectangle { color:Qt.alpha(room.t.panel,0.97);radius:24 }
                contentItem:Flickable {
                    clip:true;contentHeight:card.implicitHeight;boundsBehavior:Flickable.StopAtBounds
                    ColumnLayout {
                        id:card
                        width:parent.width;spacing:11
                        GroupAvatar {
                            visible:room.group && stream.height>265;Layout.alignment:Qt.AlignHCenter;t:room.t
                            name:chat.title;key:room.ui.current;faces:chat.group.faces||[];glyph:room.person.avatar||"";implicitWidth:68
                        }
                        Avatar {
                            visible:!room.group && stream.height>265;Layout.alignment:Qt.AlignHCenter;t:room.t
                            key:room.ui.current;name:room.ui.recipient;glyph:room.person.avatar||"";implicitWidth:66
                        }
                        Ink { Layout.fillWidth:true;text:room.ui.recipient;bold:true;size:19;horizontalAlignment:Text.AlignHCenter }
                        Ink {
                            Layout.fillWidth:true;horizontalAlignment:Text.AlignHCenter
                            text:room.invited ? "邀请你加入群聊。加入后可以收到新消息。" :
                                room.alone ? ((chat.group.offers||[]).length ? "正在等待好友接受邀请" : "邀请好友加入群聊") :
                                room.ui.archived ? "本机暂无聊天记录" : !room.group && !room.writable ? "发送消息前，请先确认对方的设备。" : "还没有消息，打个招呼吧。"
                            size:14;color:room.t.muted;wrapMode:Text.Wrap
                        }
                        Flow {
                            visible:room.invited;Layout.alignment:Qt.AlignHCenter;Layout.maximumWidth:card.width;spacing:8
                            Hit { text:"拒绝";onClicked:chat.groupAction("decline") }
                            Hit { text:"接受邀请";solid:true;onClicked:chat.groupAction("accept") }
                        }
                        Hit { visible:room.alone;Layout.alignment:Qt.AlignHCenter;text:"查看成员和邀请";soft:true;onClicked:room.ui.navigate("info") }
                    }
                }
            }
            Hit {
                anchors.right:parent.right;anchors.bottom:parent.bottom;anchors.margins:14
                visible:chat.detached || (!room.follow && !stream.atYEnd && !stream.moving)
                label:"回到最新消息";symbol:"down";solid:true;z:4
                onClicked:{ if (chat.detached) chat.latestHistory();room.latest() }
            }
        }
        Rectangle {
            visible:room.progress && !room.mini;Layout.fillWidth:true;implicitHeight:Math.max(54,transfer.implicitHeight+6);color:room.t.panel
            RowLayout {
                id:transfer;anchors.fill:parent;anchors.leftMargin:14
                Ink { Layout.fillWidth:true;text:phone.pending ? (room.ui.online?"文件尚未发送":"等待恢复连接，文件尚未发送") : chat.fileStatus;size:13;wrapMode:Text.Wrap }
                Hit { visible:phone.pending||chat.fileRetry;enabled:room.ui.online;text:"重试";onClicked:phone.pending?phone.resume(false):chat.retryFile() }
                Hit { text:phone.pending||chat.fileBusy||chat.fileRetry?"取消":"关闭";onClicked:phone.pending?phone.resume(true):chat.fileBusy||chat.fileRetry?chat.cancelFile():chat.dismissFile() }
            }
            Rectangle { anchors.bottom:parent.bottom;height:3;color:room.t.solid;width:Math.max(0,chat.fraction)*parent.width }
        }
        Rectangle {
            Layout.fillWidth:true;implicitHeight:Math.max(50,quote.implicitHeight+12);visible:!!chat.quote && room.writable && !room.mini;color:room.t.panel
            RowLayout {
                anchors.fill:parent;anchors.leftMargin:14
                Ink { id:quote;Layout.fillWidth:true;text:chat.recipientName+"  "+chat.quote;maximumLineCount:2;wrapMode:Text.Wrap;color:room.t.accent;size:14 }
                Hit { symbol:"x";label:"取消回复";onClicked:chat.quoteMessage("","") }
            }
        }
        Ink {
            visible:room.ui.archived;Layout.fillWidth:true;padding:14
            text:"已非好友，仅显示本机记录";size:14;color:room.t.muted
            horizontalAlignment:Text.AlignHCenter;wrapMode:Text.Wrap
            background:Rectangle { color:room.t.panel }
        }
        Rectangle {
            visible:!room.ui.archived && !room.invited && !room.alone && !room.limited
            Layout.fillWidth:true;implicitHeight:input.implicitHeight+(room.mini?2:room.compact?4:12);color:room.t.panel
            Rectangle { width:parent.width;height:1/Screen.devicePixelRatio;color:room.t.line }
            Rectangle { visible:room.mini && room.progress;height:3;color:room.t.solid;width:Math.max(0,chat.fraction)*parent.width }
            RowLayout {
                id:input;anchors.left:parent.left;anchors.right:parent.right;anchors.margins:6;anchors.verticalCenter:parent.verticalCenter;spacing:4
                Hit { visible:room.mini && room.check && chat.trust==="unverified";symbol:"shield-check";label:"核对安全号码";soft:true;onClicked:room.ui.navigate("verify") }
                Hit { visible:room.mini && room.progress;symbol:"file";label:"查看文件进度";soft:true;onClicked:room.ui.blur() }
                Hit { visible:room.mini && room.writable && !!chat.quote;text:"回复中";symbol:"x";label:"取消回复";soft:true;onClicked:chat.quoteMessage("","") }
                Hit { visible:!room.mini || !room.progress;symbol:"paperclip";label:"附件";Layout.alignment:Qt.AlignBottom;enabled:room.writable && chat.attachments && !phone.busy && !chat.fileBusy && !chat.fileRetry
                    onClicked:room.ui.menu([["photo","选择图片",()=>phone.choose("image")],["file","选择文件",()=>phone.choose("file")]],"发送给 "+chat.title,room.handle) }
                ScrollView {
                    Layout.fillWidth:true;Layout.preferredHeight:Math.max(46,Math.min(message.contentHeight+23,Math.max(room.compact?46:62,Math.min(128,room.height*0.33))))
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
                        font.pixelSize:16*phone.scale;wrapMode:TextEdit.Wrap;leftPadding:14;rightPadding:14;topPadding:room.mini?7:11;bottomPadding:topPadding
                        background:null
                        inputMethodHints:Qt.ImhNoFullscreen | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                        Accessible.name:"输入消息"
                    }
                }
                Hit { symbol:"send";solid:true;label:"发送";Layout.alignment:Qt.AlignBottom;enabled:room.writable && !!message.text.trim() && chat.fitsMessage(message.text);onClicked:room.submit() }
            }
        }
    }
}
