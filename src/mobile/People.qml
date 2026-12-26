import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id:directory
    readonly property var ui:ApplicationWindow.window
    readonly property var t:ui.colors
    readonly property string query:lookup.text.trim().toLowerCase()
    readonly property bool pending:chat.requests.some(person=>person.account===chat.match.account)
    readonly property var friends:chat.groupFriends.filter(person=>!query || (person.name||"").toLowerCase().includes(query) || (person.username||"").toLowerCase().includes(query))
    readonly property bool known:chat.groupFriends.some(person=>person.account===chat.match.account)
    spacing:8
    RowLayout {
        Layout.fillWidth:true;Layout.leftMargin:20;Layout.rightMargin:10;Layout.topMargin:10
        Ink { text:"联系人";size:27;bold:true;Layout.fillWidth:true }
        Hit { symbol:"users";text:"建群";soft:true;enabled:chat.groupsReady;onClicked:directory.ui.navigate("create") }
    }
    RowLayout {
        Layout.fillWidth:true;Layout.leftMargin:16;Layout.rightMargin:8
        Field {
            id:lookup;Layout.fillWidth:true;placeholderText:"搜索好友或输入用户名";maximumLength:24;onAccepted:find.clicked()
            rightPadding:clearer.visible?46:15
            Hit { id:clearer;anchors.right:parent.right;anchors.verticalCenter:parent.verticalCenter;symbol:"x";label:"清空搜索";visible:!!lookup.text;onClicked:{lookup.clear();Qt.inputMethod.hide()} }
        }
        Hit { id:find;symbol:"search";label:"查找好友";onClicked:{Qt.inputMethod.hide();if(lookup.text.trim())chat.search(lookup.text.trim())} }
    }
    Flickable {
        Layout.fillHeight:true;Layout.fillWidth:true;contentHeight:people.implicitHeight+24;clip:true
        boundsBehavior:Flickable.StopAtBounds
        ScrollBar.vertical:ScrollBar {}
        Column {
            id:people;width:parent.width
            Ink {
                visible:!!directory.query && !directory.friends.length && (!chat.match.account || chat.match.username!==directory.query)
                text:chat.searched && !chat.match.account ? "没有找到该用户" : "点右侧的搜索图标查找完整用户名"
                width:parent.width;wrapMode:Text.Wrap;padding:18;size:14;color:directory.t.muted
            }
            ChoiceRow {
                visible:chat.searched && !!chat.match.account && chat.match.username===directory.query && !directory.known && !directory.pending
                width:parent.width
                text:chat.match.name||""
                detail:"@"+(chat.match.username||"")
                face:"p/"+(chat.match.account||"");badge:chat.match.avatar||""
                tail:"添加好友"
                onClicked:{chat.relate(chat.match.account,"request");lookup.clear()}
            }
            Ink { visible:chat.requests.length>0;text:"好友申请";padding:18;size:14;bold:true;color:directory.t.accent }
            Repeater {
                model:chat.requests
                delegate:ChoiceRow {
                    required property var modelData
                    width:parent.width;text:modelData.name||modelData.username||"好友申请";face:"p/"+modelData.account
                    detail:"@"+(modelData.username||"");tail:modelData.incoming?"处理":"等待回复";arrow:!!modelData.incoming
                    onClicked:{
                        const id=modelData.account
                        if (modelData.incoming) directory.ui.menu([["tick","接受申请",()=>chat.relate(id,"accept")],["x","拒绝申请",()=>chat.relate(id,"reject"),true]])
                    }
                }
            }
            Ink { text:(directory.query?"搜索结果  ":"我的好友  ")+directory.friends.length;visible:directory.friends.length>0;padding:18;size:14;bold:true;color:directory.t.accent }
            Column {
                visible:!directory.query && !chat.groupFriends.length && !chat.requests.length
                width:parent.width-48;x:24;spacing:12;topPadding:48
                Glyph { anchors.horizontalCenter:parent.horizontalCenter;symbol:"users";tint:directory.t.accent;width:38;height:38 }
                Ink { anchors.horizontalCenter:parent.horizontalCenter;text:"添加第一位好友";size:18;bold:true }
                Ink { width:parent.width;horizontalAlignment:Text.AlignHCenter;wrapMode:Text.Wrap;text:"输入对方完整的用户名，点搜索后发送好友申请。";color:directory.t.muted }
            }
            Repeater {
                model:directory.friends
                delegate:ChoiceRow {
                    required property var modelData
                    width:parent.width;text:modelData.name||"";face:"p/"+modelData.account;badge:modelData.avatar||""
                    detail:"@"+(modelData.username||"");online:!!modelData.online
                    tail:online?"在线":""
                    onClicked:directory.ui.talk(modelData.account,false)
                }
            }
            Ink { visible:chat.blocks.length>0;text:"黑名单";padding:18;size:14;bold:true;color:directory.t.muted }
            Repeater {
                model:chat.blocks
                delegate:ChoiceRow {
                    required property var modelData
                    width:parent.width;text:modelData.name||modelData.username||"已屏蔽";tail:"解除"
                    onClicked:chat.relate(modelData.account,"unblock")
                }
            }
        }
    }
}
