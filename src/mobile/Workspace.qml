import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

Item {
    id: view
    readonly property var ui: ApplicationWindow.window
    readonly property var t: ui.colors
    readonly property bool split: ui.wide && ui.section==="chats"
    readonly property bool mainVisible: !ui.talking || split
    Rectangle {
        id: list
        visible: view.mainVisible
        color:view.t.panel;height:parent.height
        width:view.split ? Math.min(400,view.width*0.39) : view.width
        ColumnLayout {
            anchors.fill: parent;spacing:0
            Rectangle {
                visible:!view.ui.online;Layout.fillWidth:true;height:34;color:view.t.wash
                Ink { anchors.centerIn:parent;text:"正在重新连接…";size:13;color:view.t.accent }
            }
            Loader {
                Layout.fillWidth:true;Layout.fillHeight:true
                source: view.ui.section==="chats" ? "Inbox.qml" : view.ui.section==="people" ? "People.qml" : "Options.qml"
            }
            Rectangle { Layout.fillWidth:true;implicitHeight:1;color:view.t.line }
            RowLayout {
                Layout.fillWidth:true;spacing:0
                Repeater {
                    model:[["chats","消息","message-circle"],["people","联系人","users"],["settings","设置","settings"]]
                    delegate:ItemDelegate {
                        required property var modelData
                        readonly property bool current:view.ui.section===modelData[0]
                        Layout.fillWidth:true;Layout.preferredWidth:1
                        implicitHeight:Math.max(68,contentItem.implicitHeight+12)
                        Accessible.name:modelData[1];focusPolicy:Qt.NoFocus
                        background:Rectangle { color:view.t.panel }
                        contentItem:Column {
                            spacing:3
                            Rectangle {
                                anchors.horizontalCenter:parent.horizontalCenter
                                width:60;height:31;radius:16;color:current ? view.t.wash : "transparent"
                                Glyph { anchors.centerIn:parent;symbol:modelData[2];tint:current ? view.t.accent:view.t.muted;width:23;height:23 }
                                Rectangle { visible:modelData[0]==="people" && chat.requests.some(person=>person.incoming);color:view.t.danger;width:9;height:9;radius:5;x:39;y:2 }
                            }
                            Ink { anchors.horizontalCenter:parent.horizontalCenter;text:modelData[1];color:current ? view.t.accent:view.t.muted;bold:current;size:12 }
                        }
                        onClicked:view.ui.home(modelData[0])
                    }
                }
            }
        }
    }
    Rectangle {
        x:view.split ? list.width : 0
        width:view.width-x;height:view.height
        color:view.t.canvas
        visible: view.ui.talking || view.split
        Column {
            visible:!view.ui.talking
            anchors.centerIn:parent;spacing:18
            Brand { t:view.t;implicitWidth:74;anchors.horizontalCenter:parent.horizontalCenter }
            Ink { text:"选择一段会话";size:18;bold:true;anchors.horizontalCenter:parent.horizontalCenter }
        }
        Loader { anchors.fill:parent;active:view.ui.talking;source:"Room.qml" }
    }
    Rectangle { x:list.width-1;width:1;height:parent.height;visible:view.split;color:view.t.line }
    Loader {
        anchors.fill:parent
        active:!!view.ui.page && view.ui.page!=="connection"
        source:active ? "Details.qml" : ""
    }
}
