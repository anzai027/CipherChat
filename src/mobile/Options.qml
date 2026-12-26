import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

Flickable {
    id:page
    readonly property var ui:ApplicationWindow.window
    readonly property var t:ui.colors
    contentHeight:body.implicitHeight+20;clip:true
    boundsBehavior:Flickable.StopAtBounds
    ScrollBar.vertical:ScrollBar {}
    component Section: Ink {
        width:parent.width;size:13;color:page.t.accent;bold:true
        topPadding:20;bottomPadding:6;leftPadding:18
    }
    component Setting: ChoiceRow {
        width:parent.width
        implicitHeight:Math.max(53,contentItem.implicitHeight+16)
    }
    Column {
        id:body
        width:Math.min(620,page.width-16);anchors.horizontalCenter:parent.horizontalCenter
        Ink { text:"设置";leftPadding:10;topPadding:14;bottomPadding:16;size:26;bold:true }
        ItemDelegate {
            id:identity
            width:parent.width;implicitHeight:Math.max(108,contentItem.implicitHeight+32);padding:18
            focusPolicy:Qt.NoFocus
            Accessible.name:"个人资料，"+(chat.profile.name||chat.nick)
            background:Rectangle {
                color:identity.down?page.t.pressed:page.t.wash;radius:24
                Image {
                    anchors.right:parent.right;anchors.rightMargin:18;anchors.verticalCenter:parent.verticalCenter
                    width:parent.width*0.9;height:(parent.height-16)*2;scale:0.5;transformOrigin:Item.Right
                    source:chat.art.wallpaper(1,page.t.dark);fillMode:Image.Tile;opacity:0.09
                }
            }
            contentItem:RowLayout {
                spacing:16
                Avatar {
                    implicitWidth:66;t:page.t;name:chat.profile.name||chat.nick
                    key:"p/"+(chat.profile.account||"");glyph:chat.profile.avatar||"";rim:page.t.wash
                }
                ColumnLayout {
                    Layout.fillWidth:true;spacing:4
                    Ink { Layout.fillWidth:true;text:chat.profile.name||chat.nick;size:21;bold:true }
                    Ink { Layout.fillWidth:true;text:"@"+(chat.profile.username||"");size:14;color:page.t.accent }
                }
                Glyph { symbol:"square-pen";tint:page.t.accent;implicitWidth:20;implicitHeight:20 }
            }
            onClicked:page.ui.navigate("profile")
        }
        Section { text:"账号与隐私" }
        Setting { text:"安全中心";symbol:"shield-check";onClicked:page.ui.navigate("security") }
        Setting { text:"应用锁";symbol:"lock-keyhole";tail:guard.enabled ? "已开启":"未开启";onClicked:page.ui.navigate("lock") }
        Setting { text:"修改密码";symbol:"square-pen";onClicked:page.ui.navigate("password") }
        Setting { text:"通知隐私";symbol:"bell";tail:page.ui.apple?"应用内":phone.notifications?"":"未授权";onClicked:page.ui.navigate("notifications") }
        Section { text:"外观与动效" }
        Setting {
            text:"主题";symbol:"moon";tail:["跟随系统","浅色","深色"][page.ui.prefs.theme]
            onClicked:page.ui.menu([["monitor","跟随系统",()=>page.ui.prefs.theme=0],["photo","浅色",()=>page.ui.prefs.theme=1],["moon","深色",()=>page.ui.prefs.theme=2]],"选择主题")
        }
        Setting { text:"聊天壁纸";symbol:"photo";tail:["纯色","随笔","潮汐","星轨"][page.ui.prefs.wallpaper]||"";onClicked:page.ui.navigate("wallpaper") }
        Setting {
            text:"减少动态效果";symbol:"motion";arrow:false
            rightPadding:76
            Accessible.checkable:true;Accessible.checked:page.t.reduced
            onClicked:{
                if (phone.reduced) page.ui.hint("系统已关闭动画")
                else page.ui.prefs.reduced=!page.ui.prefs.reduced
            }
            Rectangle {
                anchors.right:parent.right;anchors.rightMargin:14;anchors.verticalCenter:parent.verticalCenter
                width:42;height:24;radius:12;color:page.t.reduced?page.t.solid:page.t.line
                Rectangle {
                    x:page.t.reduced?21:3;y:3;width:18;height:18;radius:9
                    color:page.t.reduced?page.t.solidText:page.t.panel
                    Behavior on x { NumberAnimation{duration:page.t.press} }
                }
            }
        }
        Item { width:parent.width;height:18
            Rectangle { width:parent.width-32;height:1;color:page.t.line;anchors.centerIn:parent }
        }
        Setting { visible:guard.enabled;text:"立即锁定";symbol:"lock-keyhole";arrow:false;onClicked:guard.lock() }
        Setting { text:"退出登录";danger:true;symbol:"exit";arrow:false;onClicked:page.ui.ask("退出登录？","本机的加密聊天记录会保留。","退出",()=>chat.logout()) }
    }
}
