import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: inbox
    objectName:"mobileInbox"
    readonly property var ui: ApplicationWindow.window
    readonly property var t: ui.colors
    property date today:new Date()
    readonly property string title:({unread:"未读",groups:"群聊",muted:"静音"})[ui.scope] || "消息"
    readonly property bool filtered:!!ui.scope
    function choose() {
        const app=ui
        const items=[["","全部消息","message-circle"],["unread","未读消息","unread"],
                     ["groups","群聊","users"],["muted","已静音","bell-off"]]
        app.menu(items.map(item=>[app.scope===item[0]?"tick":item[2],item[1],()=>app.scope=item[0]]),"筛选会话")
    }
    Connections {
        target:inbox.ui
        function onScopeChanged() { chat.filter(search.text,inbox.ui.scope);stream.positionViewAtBeginning() }
        function onSearchingChanged() {
            if (inbox.ui.searching) search.forceActiveFocus()
            else { search.clear();inbox.ui.blur() }
        }
    }
    spacing:0
    Connections {
        target:inbox.ui
        function onFindChat(){inbox.ui.searching=true;search.forceActiveFocus();search.selectAll()}
    }
    function step(direction) {
        if (!stream.count) return
        const list=stream.model
        const row=i=>list.data(list.index(i,0),Qt.UserRole)
        let next=direction>0 ? 0 : stream.count-1
        if (ui.talking) {
            for (let i=0;i<stream.count;i++) {
                if (!row(i).selected) continue
                next=(i+direction+stream.count)%stream.count
                break
            }
        }
        stream.positionViewAtIndex(next,ListView.Contain)
        const item=row(next)
        ui.talk(item.group ? item.room : item.account,!!item.group)
    }
    readonly property bool browsing: visible && ui.wide && ui.controls && ui.online && !ui.page
    Shortcut { sequence:"Ctrl+[";enabled:inbox.browsing;onActivated:inbox.step(-1) }
    Shortcut { sequence:"Ctrl+]";enabled:inbox.browsing;onActivated:inbox.step(1) }
    function recent(value) {
        if (!value) return ""
        const time=new Date(Number(value))
        const day=d=>Date.UTC(d.getFullYear(),d.getMonth(),d.getDate())/86400000
        const days=day(today)-day(time)
        if (!days) return Qt.formatTime(time,"hh:mm")
        if (days===1) return "昨天"
        if (days>1 && days<7) return "周"+"日一二三四五六"[time.getDay()]
        return Qt.formatDate(time,time.getFullYear()===today.getFullYear()?"MM-dd":"yy-MM-dd")
    }
    Timer {
        interval:60000;repeat:true;running:inbox.visible && inbox.ui.active
        onTriggered:inbox.today=new Date()
    }
    function preview(entry) {
        if (entry.invited) return "邀请你加入群聊"
        // 摘要开头的转向符由矢量图标绘制，避免系统字体缺字。
        const label=entry.filename ? (entry.kind==="photo" ? "图片 · " : "文件 · ")+entry.filename
                                   : (entry.preview||"").replace(/^↳ /,"")
        if (!label) return entry.group ? "群聊" : "开始聊天"
        return (entry.group && entry.author ? entry.author+" · " : "")+label.replace(/[\r\n]+/g," ")
    }
    RowLayout {
        Layout.fillWidth:true;Layout.leftMargin:18;Layout.rightMargin:14;Layout.topMargin:10;Layout.bottomMargin:9;spacing:8
        Brand { t:inbox.t;implicitWidth:34 }
        ItemDelegate {
            id:folder
            Layout.fillWidth:true;Layout.minimumWidth:0;implicitHeight:Math.max(48,contentItem.implicitHeight+4)
            padding:0;focusPolicy:Qt.NoFocus
            Accessible.name:"筛选会话，当前为"+(inbox.filtered?inbox.title:"全部消息")
            background:Rectangle { radius:16;color:folder.down?inbox.t.pressed:"transparent" }
            contentItem:RowLayout {
                spacing:3
                Ink { text:inbox.title;size:24;bold:true;color:inbox.filtered?inbox.t.accent:inbox.t.ink;Layout.minimumWidth:0 }
                Glyph { symbol:"chevron-right";rotation:90;tint:inbox.filtered?inbox.t.accent:inbox.t.muted;implicitWidth:18;implicitHeight:18 }
                Item { Layout.fillWidth:true }
            }
            onClicked:inbox.choose()
        }
        Hit { symbol:search.visible?"x":"search";label:search.visible?"关闭搜索":"搜索会话"
            onClicked:inbox.ui.searching=!inbox.ui.searching }
        Hit { symbol:"square-pen";label:"新建会话";soft:true;onClicked:inbox.ui.home("people") }
    }
    Field {
        id:search;visible:inbox.ui.searching
        Layout.fillWidth:true;Layout.leftMargin:16;Layout.rightMargin:16;Layout.bottomMargin:6
        placeholderText:inbox.filtered?"搜索"+inbox.title+"会话":"搜索会话";symbol:"search"
        inputMethodHints:Qt.ImhNoFullscreen | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
        onTextChanged:chat.filter(text,inbox.ui.scope)
        onAccepted:{
            const hit=stream.count===1?chat.filtered(text,0):null
            if (hit && (hit.room || hit.account)) inbox.ui.talk(hit.room||hit.account,!!hit.group)
            else inbox.ui.blur()
        }
    }
    ListView {
        id:stream
        Layout.fillHeight:true;Layout.fillWidth:true;clip:true
        model:chat.conversations
        boundsBehavior:Flickable.StopAtBounds
        ScrollBar.vertical:ScrollBar {}
        delegate:ItemDelegate {
            id:card
            required property var entry
            required property int index
            readonly property bool selected:inbox.ui.wide && inbox.ui.talking && !!entry.selected
            readonly property bool archived:chat.contactsReady && !entry.group && !entry.username
            readonly property string name:!entry.group && (!entry.name || entry.name===entry.account) ?
                (archived ? "旧会话" : "正在同步…") : entry.name||""
            readonly property string handle:archived ? "已非好友" : entry.group?"":inbox.ui.handle(entry)
            readonly property string title:name+(handle?"  "+handle:"")
            readonly property string cue:entry.invited ? "" : (entry.preview||"").startsWith("↳ ") ? "reply" :
                                         entry.filename ? (entry.kind==="photo" ? "photo" : "file") : ""
            width:ListView.view.width
            leftPadding:16;rightPadding:16
            implicitHeight:Math.max(80,contentItem.implicitHeight+22)
            Accessible.name:title+(entry.unread?"，"+entry.unread+" 条未读":"")
            background: Rectangle {
                color:card.down ? inbox.t.pressed : card.selected ? inbox.t.wash : card.hovered || card.entry.pinned ? inbox.t.over : inbox.t.panel
                Rectangle { width:3;height:parent.height-18;anchors.verticalCenter:parent.verticalCenter
                    visible:card.selected;color:inbox.t.accent;radius:2 }
                Rectangle {
                    visible:card.index+1<stream.count && !card.selected
                    x:83;width:parent.width-x-16;height:1/Screen.devicePixelRatio
                    anchors.bottom:parent.bottom;color:inbox.t.line
                }
            }
            contentItem:RowLayout {
                spacing:13
                Avatar { t:inbox.t;visible:!card.entry.group;name:card.name;glyph:card.entry.avatar||"";key:card.entry.key;online:!!card.entry.online;implicitWidth:52 }
                GroupAvatar { t:inbox.t;visible:!!card.entry.group;faces:card.entry.faces||[];key:card.entry.key;name:card.entry.name||"";glyph:card.entry.avatar||"";implicitWidth:52 }
                ColumnLayout {
                    Layout.fillWidth:true;spacing:4
                    RowLayout {
                        Layout.fillWidth:true
                        Ink { Layout.fillWidth:true;bold:true;size:17;text:card.name }
                        Glyph { symbol:"pin";tint:inbox.t.muted;visible:!!card.entry.pinned }
                        Glyph { symbol:"bell-off";tint:inbox.t.muted;visible:!!card.entry.muted }
                        MessageStatus { visible:!!card.entry.mark;mark:card.entry.mark||"";t:inbox.t;interactive:false;implicitWidth:18;implicitHeight:16 }
                        Ink { text:inbox.recent(card.entry.last);size:12;color:card.entry.unread && !card.entry.muted ? inbox.t.accent:inbox.t.muted }
                    }
                    Ink { visible:!!text;text:card.handle;size:12;color:inbox.t.accent;Layout.fillWidth:true;elide:Text.ElideMiddle }
                    RowLayout {
                        Layout.fillWidth:true;spacing:5
                        Glyph {
                            visible:!!card.cue;symbol:card.cue
                            implicitWidth:Math.round(16*phone.scale);implicitHeight:implicitWidth
                            tint:card.entry.unread?inbox.t.accent:inbox.t.muted
                        }
                        Ink { Layout.fillWidth:true;size:14;color:card.entry.unread?inbox.t.ink:inbox.t.muted;text:inbox.preview(card.entry);maximumLineCount:1 }
                        Rectangle {
                            visible:!!card.entry.unread;implicitWidth:Math.max(22,count.implicitWidth+12);implicitHeight:Math.max(22,count.implicitHeight+4);radius:height/2
                            color:card.entry.muted ? inbox.t.muted : inbox.t.solid
                            Ink { id:count;anchors.centerIn:parent;text:card.entry.unread>99 ? "99+" : String(card.entry.unread||0);size:12;bold:true;color:inbox.t.solidText }
                        }
                    }
                }
            }
            property bool held:false
            onPressed:held=false
            onClicked:if (!held) inbox.ui.talk(entry.group ? entry.room : entry.account,!!entry.group)
            TapHandler { acceptedDevices:PointerDevice.Mouse | PointerDevice.TouchPad | PointerDevice.Stylus;acceptedButtons:Qt.RightButton; onTapped:card.actions() }
            TapHandler {
                longPressThreshold:0.48
                onLongPressed:card.actions()
            }
            function actions() {
                const item=entry
                const contact=title
                if (item.invited) return
                held=true
                inbox.ui.menu([[item.pinned?"unpin":"pin",item.pinned?"取消置顶":"置顶",()=>chat.configure(item.key,!item.pinned,!!item.muted)],
                    ["bell-off",item.muted?"取消静音":"静音",()=>chat.configure(item.key,!!item.pinned,!item.muted)],
                    ["ticks","标为已读",()=>chat.markRead(item.key)],
                    ["trash","清空本机记录",()=>inbox.ui.ask("清空聊天记录？","只清空本机与「"+contact+"」的聊天记录，保留待发送消息。","清空",()=>chat.clearConversation(item.key)),true]],contact)
            }
        }
        Column {
            anchors.centerIn:parent;spacing:12;visible:stream.count===0 && height<=stream.height
            width:parent.width-24
            Rectangle {
                anchors.horizontalCenter:parent.horizontalCenter
                width:76;height:76;radius:38;color:inbox.t.wash;visible:stream.height>=260
                Glyph { anchors.centerIn:parent;symbol:search.text ? "search" : "message-circle";tint:inbox.t.accent;width:36;height:36 }
            }
            Ink { width:parent.width;horizontalAlignment:Text.AlignHCenter;wrapMode:Text.Wrap;bold:true;size:19
                text:search.text?"没有找到会话":inbox.ui.scope==="unread"?"没有未读消息":inbox.ui.scope==="groups"?"还没有群聊":inbox.ui.scope==="muted"?"没有静音会话":"还没有会话" }
            Ink { visible:!inbox.filtered;width:parent.width;horizontalAlignment:Text.AlignHCenter;wrapMode:Text.Wrap;size:14;color:inbox.t.muted;text:search.text?"试试昵称或用户名":"添加好友，开始第一次加密聊天" }
            Hit { anchors.horizontalCenter:parent.horizontalCenter;visible:!search.text;text:inbox.filtered?"查看全部消息":"添加好友";solid:true
                onClicked:if(inbox.filtered)inbox.ui.scope="";else inbox.ui.home("people") }
        }
    }
}
