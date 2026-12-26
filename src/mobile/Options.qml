import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

Flickable {
    id:page
    readonly property var ui:ApplicationWindow.window
    readonly property var t:ui.colors
    contentHeight:body.implicitHeight+24;clip:true
    Column {
        id:body;width:parent.width;spacing:3
        Ink { text:"设置";padding:20;size:28;bold:true }
        ChoiceRow {
            width:parent.width;text:chat.profile.name || chat.nick;detail:"@"+(chat.profile.username||"")
            face:"p/"+(chat.profile.account||"");badge:chat.profile.avatar||""
            onClicked:page.ui.navigate("profile")
        }
        ChoiceRow { width:parent.width;text:"安全中心";symbol:"shield-check";onClicked:page.ui.navigate("security") }
        ChoiceRow { width:parent.width;text:"应用锁";symbol:"lock-keyhole";tail:guard.enabled ? "已开启":"未开启";onClicked:page.ui.navigate("lock") }
        ChoiceRow { width:parent.width;text:"修改密码";symbol:"square-pen";onClicked:page.ui.navigate("password") }
        ChoiceRow { width:parent.width;text:"通知隐私";symbol:"bell";onClicked:page.ui.navigate("notifications") }
        ChoiceRow {
            width:parent.width;text:"主题";symbol:"moon";tail:["跟随系统","浅色","深色"][page.ui.prefs.theme]
            onClicked:page.ui.menu([["monitor","跟随系统",()=>page.ui.prefs.theme=0],["photo","浅色",()=>page.ui.prefs.theme=1],["moon","深色",()=>page.ui.prefs.theme=2]])
        }
        ChoiceRow { width:parent.width;text:"聊天壁纸";symbol:"photo";onClicked:page.ui.navigate("wallpaper") }
        ChoiceRow { width:parent.width;text:"减少动态效果";symbol:"motion";tail:page.t.reduced?"已开启":"已关闭";onClicked:page.ui.prefs.reduced=!page.ui.prefs.reduced }
        ChoiceRow { width:parent.width;visible:guard.enabled;text:"立即锁定";symbol:"lock-keyhole";onClicked:guard.lock() }
        ChoiceRow { width:parent.width;text:"退出登录";danger:true;symbol:"exit";onClicked:page.ui.ask("退出登录？","本机的加密聊天记录会保留。","退出",()=>chat.logout()) }
    }
}
