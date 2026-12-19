import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtCore
ApplicationWindow {
    visible:true; title:"CipherChat"; width:860; height:600; minimumWidth:440; minimumHeight:440
    font.family:"Microsoft YaHei UI"; font.pixelSize:14
    Settings { id:prefs; property bool night:false }
    Theme { id:t; dark:prefs.night }
    background:Rectangle {
        gradient:Gradient {
            orientation:Gradient.Horizontal
            GradientStop { position:0; color:t.mist }
            GradientStop { position:1; color:t.lilac }
        }
    }
    Rectangle {
        width:390; height:378; anchors.centerIn:parent; radius:20; color:t.panel; border.color:t.line
        ColumnLayout {
            anchors.fill:parent; anchors.margins:32; spacing:12
            Image { source:"qrc:/brand.png"; Layout.preferredWidth:56; Layout.preferredHeight:56; Layout.alignment:Qt.AlignHCenter }
            Label { text:"CipherChat 已锁定"; font.pixelSize:22; font.bold:true; color:t.ink; Layout.alignment:Qt.AlignHCenter }
            Label { text:"输入本机应用锁口令，解锁后重新登录。"; color:t.muted; Layout.alignment:Qt.AlignHCenter }
            TextField {
                id:password; focus:true; echoMode:TextInput.Password; placeholderText:"本机应用锁口令"; color:t.ink
                placeholderTextColor:t.muted; Layout.fillWidth:true; Layout.preferredHeight:44; leftPadding:14
                background:Rectangle { color:t.canvas; radius:9; border.color:password.activeFocus?t.accent:t.line }
                onAccepted:enter.clicked()
            }
            Label { text:guard.warning || "忘记口令？请在新设备上通过账号恢复码恢复。"; color:!guard.warning ? t.muted : t.dark?"#ffb59c":"#a33220"; font.pixelSize:12; wrapMode:Text.Wrap; Layout.fillWidth:true }
            Button {
                id:enter; text:"解锁"; Layout.fillWidth:true; Layout.preferredHeight:44
                background:Rectangle { radius:9; color:enter.hovered?"#20795c":"#176549" }
                contentItem:Label { text:enter.text; color:"white"; horizontalAlignment:Text.AlignHCenter; verticalAlignment:Text.AlignVCenter }
                onClicked:{ guard.unlock(password.text); password.clear() }
            }
        }
    }
}
