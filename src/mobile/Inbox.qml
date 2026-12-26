import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: inbox
    readonly property var ui: ApplicationWindow.window
    readonly property var t: ui.colors
    spacing:0
    Connections {
        target:inbox.ui
        function onFindChat(){search.visible=true;search.forceActiveFocus();search.selectAll()}
    }
    RowLayout {
        Layout.fillWidth:true;Layout.leftMargin:20;Layout.rightMargin:8;Layout.topMargin:10;Layout.bottomMargin:8
        Ink { Layout.fillWidth:true;text:"消息";size:28;bold:true }
        Hit { symbol:"search";label:"搜索会话";onClicked:{search.visible=!search.visible;if (search.visible) search.forceActiveFocus();else search.clear()} }
        Hit { symbol:"square-pen";label:"新建会话";onClicked:inbox.ui.home("people") }
    }
    Field {
        id:search;visible:false
        Layout.fillWidth:true;Layout.leftMargin:16;Layout.rightMargin:16;Layout.bottomMargin:6
        placeholderText:"搜索昵称或用户名";symbol:"search"
        onTextChanged:chat.filter(text)
    }
    ListView {
        id:stream
        Layout.fillHeight:true;Layout.fillWidth:true;clip:true
        model:chat.conversations
        delegate:ItemDelegate {
            id:card
            required property var entry
            width:ListView.view.width
            leftPadding:16;rightPadding:16
            implicitHeight:Math.max(78,contentItem.implicitHeight+20)
            Accessible.name:entry.name
            background: Rectangle {
                color:card.down ? inbox.t.pressed : inbox.ui.wide && inbox.ui.talking && inbox.ui.current===card.entry.key ?
                    inbox.t.wash : card.hovered || card.entry.pinned ? inbox.t.over : inbox.t.panel
                Rectangle { width:3;height:parent.height-18;anchors.verticalCenter:parent.verticalCenter
                    visible:inbox.ui.wide && inbox.ui.talking && inbox.ui.current===card.entry.key;color:inbox.t.accent;radius:2 }
            }
            contentItem:RowLayout {
                spacing:13
                Avatar { t:inbox.t;visible:!card.entry.group;name:card.entry.name||"";glyph:card.entry.avatar||"";key:card.entry.key;online:!!card.entry.online;implicitWidth:52 }
                GroupAvatar { t:inbox.t;visible:!!card.entry.group;faces:card.entry.faces||[];key:card.entry.key;name:card.entry.name||"";glyph:card.entry.avatar||"";implicitWidth:52 }
                ColumnLayout {
                    Layout.fillWidth:true;spacing:4
                    RowLayout {
                        Layout.fillWidth:true
                        Ink { Layout.fillWidth:true;bold:true;size:17;text:card.entry.name||"" }
                        Glyph { symbol:"pin";tint:inbox.t.muted;visible:!!card.entry.pinned }
                        Glyph { symbol:"bell-off";tint:inbox.t.muted;visible:!!card.entry.muted }
                        Ink { text:card.entry.last ? Qt.formatTime(new Date(Number(card.entry.last)),"hh:mm") : "";size:12;color:inbox.t.muted }
                    }
                    RowLayout {
                        Layout.fillWidth:true
                        Ink { Layout.fillWidth:true;size:14;color:inbox.t.muted;text:card.entry.invited ? "邀请你加入群聊" : card.entry.filename || card.entry.preview || (card.entry.group ? "群聊" : "开始聊天");maximumLineCount:1 }
                        Rectangle {
                            visible:!!card.entry.unread;implicitWidth:Math.max(22,count.implicitWidth+12);implicitHeight:Math.max(22,count.implicitHeight+4);radius:height/2
                            color:card.entry.muted ? inbox.t.muted : inbox.t.solid
                            Ink { id:count;anchors.centerIn:parent;text:card.entry.unread>99 ? "99+" : String(card.entry.unread||0);size:12;bold:true;color:inbox.t.solidText }
                        }
                    }
                }
            }
            onClicked:inbox.ui.talk(entry.group ? entry.room : entry.account,!!entry.group)
            TapHandler { acceptedButtons:Qt.RightButton; onTapped:card.actions() }
            onPressAndHold:actions()
            function actions(){
                const item=entry
                if (item.invited) return
                inbox.ui.menu([[item.pinned?"unpin":"pin",item.pinned?"取消置顶":"置顶",()=>chat.configure(item.key,!item.pinned,!!item.muted)],
                    ["bell-off",item.muted?"取消静音":"静音",()=>chat.configure(item.key,!!item.pinned,!item.muted)],
                    ["ticks","标为已读",()=>chat.markRead(item.key)],
                    ["trash","清空本机记录",()=>inbox.ui.ask("清空聊天记录？","只清空本机与「"+item.name+"」的聊天记录，保留待发送消息。","清空",()=>chat.clearConversation(item.key)),true]])
            }
        }
        Column {
            anchors.centerIn:parent;spacing:14;visible:stream.count===0
            Brand { anchors.horizontalCenter:parent.horizontalCenter;t:inbox.t;implicitWidth:64 }
            Ink { anchors.horizontalCenter:parent.horizontalCenter;text:search.text ? "没有找到会话":"还没有会话";bold:true;size:19 }
            Hit { anchors.horizontalCenter:parent.horizontalCenter;visible:!search.text;text:"添加好友";soft:true;onClicked:inbox.ui.home("people") }
        }
    }
}
