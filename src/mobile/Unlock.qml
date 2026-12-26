import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Rectangle {
    id:lock
    objectName:"mobileUnlock"
    color:"#103f36"
    Theme { id:theme;dark:true }
    readonly property bool shortView:height<370
    Flickable {
        anchors.fill:parent;clip:true;boundsBehavior:Flickable.StopAtBounds
        contentHeight:Math.max(height,box.implicitHeight+32)
        ColumnLayout {
            id:box
            anchors.horizontalCenter:parent.horizontalCenter
            y:Math.max(16,(lock.height-implicitHeight)*0.42)
            width:Math.min(lock.width-44,360)
            spacing:lock.shortView?10:18
            Brand { t:theme;visible:!lock.shortView;Layout.alignment:Qt.AlignHCenter;implicitWidth:64 }
            FontMetrics { id:measure;font:heading.font }
            Label {
                id:heading
                text:measure.advanceWidth("CipherChat 已锁定")>width?"CipherChat\n已锁定":"CipherChat 已锁定"
                Accessible.name:"CipherChat 已锁定"
                color:"white";font.pixelSize:Math.round(21*phone.scale)
                font.bold:true;Layout.fillWidth:true;horizontalAlignment:Text.AlignHCenter
                wrapMode:Text.Wrap;visible:lock.height>220
            }
            TextField {
                id:secret
                Layout.fillWidth:true
                implicitHeight:Math.max(54,contentHeight+22)
                font.pixelSize:Math.round(17*phone.scale)
                leftPadding:16;color:"#102725"
                placeholderText:"应用锁口令";placeholderTextColor:"#57706a";maximumLength:256
                Accessible.name:placeholderText
                echoMode:TextInput.Password
                inputMethodHints:Qt.ImhNoFullscreen | Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhHiddenText
                onAccepted:unlock.clicked()
                background:Rectangle { radius:16;color:"#f5fffd" }
            }
            Label {
                Layout.fillWidth:true;visible:!!text;text:guard.warning;color:"#ffd6ce";wrapMode:Text.Wrap
                font.pixelSize:Math.round(14*phone.scale);textFormat:Text.PlainText
            }
            Button {
                visible:Qt.platform.os==="ios" && guard.enrolled
                text:"使用面容或触控 ID"
                Layout.fillWidth:true
                implicitHeight:Math.max(48,contentItem.implicitHeight+16)
                onClicked:{secret.clear();Qt.inputMethod.hide();guard.face()}
            }
            Button {
                id:unlock
                text:"解锁";Layout.fillWidth:true;implicitHeight:Math.max(52,contentItem.implicitHeight+16)
                background:Rectangle { radius:height/2;color:unlock.down?"#83d9b6":"#b5f9d9" }
                contentItem:Label {
                    text:unlock.text;color:"#11382d";font.pixelSize:Math.round(17*phone.scale);font.bold:true
                    horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter
                }
                onClicked:{ const value=secret.text;secret.clear();Qt.inputMethod.hide();guard.unlock(value) }
            }
        }
    }
}
