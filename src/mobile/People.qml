import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id:directory
    readonly property var ui:ApplicationWindow.window
    readonly property var t:ui.colors
    spacing:8
    RowLayout {
        Layout.fillWidth:true;Layout.leftMargin:20;Layout.rightMargin:10;Layout.topMargin:10
        Ink { text:"联系人";size:27;bold:true;Layout.fillWidth:true }
        Hit { symbol:"users";text:"建群";enabled:chat.groupsReady;onClicked:directory.ui.navigate("create") }
    }
    RowLayout {
        Layout.fillWidth:true;Layout.leftMargin:16;Layout.rightMargin:8
        Field { id:lookup;Layout.fillWidth:true;placeholderText:"输入用户名添加好友";maximumLength:24;onAccepted:find.clicked() }
        Hit { id:find;symbol:"search";label:"查找好友";onClicked:{Qt.inputMethod.hide();if(lookup.text.trim())chat.search(lookup.text.trim())} }
    }
    Flickable {
        Layout.fillHeight:true;Layout.fillWidth:true;contentHeight:people.implicitHeight+24;clip:true
        Column {
            id:people;width:parent.width
            Ink { visible:chat.searched && !chat.match.account;text:"没有找到该用户";padding:18;size:14;color:directory.t.muted }
            ChoiceRow {
                visible:chat.searched && !!chat.match.account
                width:parent.width
                text:chat.match.name||""
                detail:"@"+(chat.match.username||"")
                face:"p/"+(chat.match.account||"");badge:chat.match.avatar||""
                tail:chat.groupFriends.some(p=>p.account===chat.match.account)?"发消息":"添加好友"
                onClicked:{
                    if (tail==="发消息") directory.ui.talk(chat.match.account,false)
                    else chat.relate(chat.match.account,"request")
                }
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
            Ink { text:"我的好友  "+chat.groupFriends.length;padding:18;size:14;bold:true;color:directory.t.accent }
            Repeater {
                model:chat.groupFriends
                delegate:ChoiceRow {
                    required property var modelData
                    width:parent.width;text:modelData.name||"";face:"p/"+modelData.account;badge:modelData.avatar||""
                    detail:"@"+(modelData.username||"");online:!!modelData.online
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
