import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtCore

ApplicationWindow {
    id:win
    visible:true; title:"CipherChat"
    width:860; height:600; minimumWidth:440; minimumHeight:440
    font.family:theme.family; font.pixelSize:theme.body
    Settings { id:prefs; property bool night:false; property bool reduced:false }
    property alias night:prefs.night
    Theme {
        id:theme; dark:prefs.night
        reduced:prefs.reduced || (typeof reducedMotion!=="undefined" && reducedMotion) ||
            Qt.application.arguments.includes("--reduce-motion")
    }
    background:Rectangle { color:theme.panel }
    Landscape {
        id:art; t:theme; height:parent.height
        visible:win.width>=740; width:visible ? Math.round(win.width*0.4) : 0
    }
    Item {
        anchors.left:art.right; anchors.right:parent.right; height:parent.height
        ColumnLayout {
            anchors.centerIn:parent; width:Math.min(parent.width-64,344); spacing:14
            Image { source:"qrc:/brand.png"; visible:!art.visible; mipmap:true
                Layout.preferredWidth:52; Layout.preferredHeight:52 }
            Glyph { symbol:"lock-keyhole"; tint:theme.accent; visible:art.visible; Layout.preferredWidth:31; Layout.preferredHeight:31 }
            Label { text:"CipherChat 已锁定"; font.pixelSize:theme.title; font.weight:theme.bold; color:theme.ink }
            Label { text:"输入应用锁口令，解锁后重新登录。"; color:theme.muted; Layout.fillWidth:true; wrapMode:Text.Wrap }
            Entry {
                t:theme; objectName:"unlockSecret"; id:password; focus:true
                echoMode:TextInput.Password; placeholderText:"本机应用锁口令"
                Layout.fillWidth:true; Layout.preferredHeight:44
                onAccepted:if(enter.enabled) enter.clicked()
            }
            Press {
                t:theme; id:enter; objectName:"unlock"; text:"解锁"; primary:true
                Layout.fillWidth:true; Layout.preferredHeight:42; enabled:password.length>0
                onClicked:{ guard.unlock(password.text); password.clear() }
            }
            Label {
                text:guard.warning || "忘记口令？可在新设备使用账号恢复码。"
                color:guard.warning ? theme.danger : theme.muted; font.pixelSize:theme.caption
                wrapMode:Text.Wrap; Layout.fillWidth:true; textFormat:Text.PlainText
            }
        }
    }
}
