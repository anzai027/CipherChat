import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtCore

ApplicationWindow {
    id: app
    visible: true
    title: "CipherChat"
    color: colors.canvas
    bottomPadding: Math.max(SafeArea.margins.bottom,phone.available>0 ? Math.ceil(height-phone.available/Screen.devicePixelRatio) : 0)
    property alias colors: colors
    property alias prefs: prefs
    property string section: "chats"
    property string page: ""
    property bool talking: false
    readonly property bool apple: Qt.platform.os==="ios"
    readonly property bool wide: width>=760 && (!apple || height>=520)
    readonly property bool controls: session && !guard.locked && !sheet.visible && !confirm.visible && !viewer.visible
    readonly property rect keyboard: Qt.inputMethod.keyboardRectangle
    readonly property real inset: apple && Qt.inputMethod.visible && keyboard.width>=width*0.8
        && keyboard.y>0 && keyboard.y+keyboard.height>=height-2 ? Math.max(0,height-keyboard.y-bottomPadding) : 0
    property real slide: 0
    Behavior on slide { enabled:!edge.active; NumberAnimation { duration:colors.slide; easing.type:Easing.OutCubic } }
    signal findChat()
    signal focusMessage()
    Shortcut { sequence:"Escape"; enabled:!guard.locked; onActivated:app.back() }
    Shortcut { sequence:"Ctrl+1"; enabled:app.controls; onActivated:app.home("chats") }
    Shortcut { sequence:"Ctrl+2"; enabled:app.controls; onActivated:app.home("people") }
    Shortcut { sequence:"Ctrl+3"; enabled:app.controls; onActivated:app.home("settings") }
    Shortcut { sequence:"Ctrl+F"; enabled:app.controls; onActivated:{
        if (app.talking) app.navigate("search")
        else { app.home("chats"); Qt.callLater(()=>app.findChat()) }
    } }
    Shortcut { sequence:"Ctrl+L"; enabled:!guard.locked && guard.enabled; onActivated:guard.lock() }
    Shortcut { sequence:"Ctrl+I"; enabled:app.controls && app.talking; onActivated:app.navigate("info") }
    Shortcut { sequence:"Ctrl+J"; enabled:app.controls && app.talking && !app.page; onActivated:app.focusMessage() }
    property bool online: chat.state==="online"
    property bool session: false
    readonly property bool showing: apple && wide && width>=1130 && section==="chats" && talking &&
        ["info","verify","receipt","search"].includes(page)
    property bool activeChat: online && talking && !page && !guard.locked && active && !sheet.visible && !confirm.visible && !viewer.visible
    property string current: chat.peer ? (chat.groupSelected ? "g/" : "p/")+chat.peer : ""
    property var options: []
    property string question
    property string prompt
    property string action
    property var callback
    property var drafts: new Map()
    property string focusKey
    property string portrait
    property string scene
    property bool ready: false
    font.family: colors.family
    font.pixelSize: 15*phone.scale

    Settings {
        id: prefs
        location: chat.preferences
        category: "mobile"
        property int theme: 0
        property int wallpaper: 1
        property bool reduced: false
    }
    Theme {
        id: colors
        art: chat.art
        dark: prefs.theme===0 ? Application.styleHints.colorScheme===Qt.Dark : prefs.theme===2
        reduced: prefs.reduced || phone.reduced
    }
    function hint(text) {
        if (!text || guard.locked) return
        note.text=text
        hideNote.restart()
    }
    function see() { chat.reading=activeChat }
    onActiveChatChanged: see()
    function navigate(key) {
        Qt.inputMethod.hide()
        page=key
    }
    function home(tab) {
        page=""
        talking=false
        section=tab
        chat.filter("")
        Qt.inputMethod.hide()
    }
    function talk(id,group) {
        if (!id || !online) return
        if (group) chat.selectGroup(id)
        else chat.select(id)
        section="chats"
        page=""
        talking=true
        see()
        Qt.inputMethod.hide()
    }
    function ask(title,text,button,fn) {
        question=title; prompt=text; action=button; callback=fn
        Qt.inputMethod.hide()
        confirm.open()
    }
    function menu(items) {
        options=items
        Qt.inputMethod.hide()
        sheet.open()
    }
    function back() {
        if (viewer.visible) viewer.close()
        else if (confirm.visible) confirm.close()
        else if (sheet.visible) sheet.close()
        else if (Qt.inputMethod.visible) Qt.inputMethod.hide()
        else if (guard.locked) phone.minimize()
        else if (page) navigate("")
        else if (talking) home("chats")
        else if (section!=="chats") home("chats")
        else phone.minimize()
    }
    onClosing: function(event) { event.accepted=false; back() }
    Shortcut { sequence: "Back"; onActivated: app.back() }
    Connections {
        target: guard
        function onSwitched() {
            if (guard.locked) {
                confirm.close(); sheet.close(); viewer.close()
                drafts.clear(); page=""; options=[]; callback=null
                hideNote.stop(); note.text=""
                Qt.inputMethod.hide()
            }
        }
    }
    Connections {
        target: phone
        function onToast(text) { app.hint(text) }
        function onDisplay(source) { viewer.photo=source; viewer.open() }
        function onTested(ok) { app.hint(ok ? "连接成功，已核对服务器身份" : "连接失败，请检查地址和证书") }
    }
    Connections {
        target: chat
        function onFeedback(text,file) {
            if (text!=="已另存一份" && text!=="已保存到本机") app.hint(text)
        }
        function onBanner(text) { if (app.active && !guard.locked) app.hint(text) }
        function onRoomCreated(room) { app.talk(room,true) }
        function onChanged() {
            if (chat.state==="online") app.session=true
            if (chat.state==="offline" && app.session) {
                app.session=false
                app.home("chats"); drafts.clear(); sheet.close(); confirm.close(); viewer.close()
            }
        }
    }

    Loader {
        id: surface
        anchors.fill: parent
        anchors.bottomMargin: app.inset
        transform: Translate { x:app.page==="connection" ? app.slide : 0 }
        active: !guard.locked
        source: app.page==="connection" ? "Connection.qml" : app.session ? "Workspace.qml" : "SignIn.qml"
    }
    Item {
        width:24;height:parent.height
        visible:app.apple && !guard.locked && !sheet.visible && !confirm.visible && !viewer.visible &&
                ((!app.showing && !!app.page) || (!app.wide && app.talking))
        DragHandler {
            id:edge
            target:null
            yAxis.enabled:false
            xAxis.minimum:0
            dragThreshold:10
            onActiveTranslationChanged: if (active) app.slide=Math.max(0,activeTranslation.x)
            onCanceled:app.slide=0
            onActiveChanged:if(!active) {
                const back=app.slide>Math.min(108,app.width*0.25)
                app.slide=0
                if(back) app.back()
            }
        }
    }
    Loader { anchors.fill:parent; anchors.bottomMargin:app.inset; active:guard.locked; source:"Unlock.qml" }
    Drawer {
        id: sheet
        parent: Overlay.overlay
        edge: Qt.BottomEdge
        width: Math.min(parent.width,560)
        x: (parent.width-width)/2
        height: Math.min(content.implicitHeight+30+app.bottomPadding,parent.height*0.8)
        dragMargin: 0
        padding: 8
        bottomPadding: app.bottomPadding+10
        background: Rectangle { color:colors.panel; topLeftRadius:26; topRightRadius:26 }
        contentItem: Flickable {
            contentHeight:content.implicitHeight; clip:true
            Column {
                id:content
                width:parent.width
                Item { width:parent.width;height:20
                    Rectangle { width:40;height:4;radius:2;color:colors.line;anchors.centerIn:parent }
                }
                Repeater {
                    model:app.options
                    delegate: ChoiceRow {
                        required property var modelData
                        width: parent.width
                        text: modelData[1]; symbol: modelData[0]; danger: !!modelData[3]; arrow:false
                        onClicked: { const fn=modelData[2]; sheet.close(); fn() }
                    }
                }
            }
        }
    }
    Popup {
        id:confirm
        parent:Overlay.overlay
        anchors.centerIn:parent
        width:Math.min(parent.width-40,390)
        modal:true;focus:true;padding:22
        background: Rectangle { color:colors.panel;radius:26 }
        contentItem:ColumnLayout {
            spacing:16
            Ink { text:app.question;size:20;bold:true;wrapMode:Text.Wrap;Layout.fillWidth:true }
            Ink { text:app.prompt;wrapMode:Text.Wrap;Layout.fillWidth:true;color:colors.muted }
            RowLayout {
                Layout.alignment:Qt.AlignRight
                Hit { text:"取消";onClicked:confirm.close() }
                Hit { text:app.action; danger:true; onClicked:{ const fn=app.callback; confirm.close();if (fn) fn() } }
            }
        }
    }
    Popup {
        id:viewer
        property url photo
        parent:Overlay.overlay
        width:parent.width;height:parent.height;padding:0;modal:true;focus:true
        background:Rectangle { color:"#0c1316" }
        Image { anchors.fill:parent;fillMode:Image.PreserveAspectFit;source:viewer.photo;autoTransform:true;cache:false }
        Hit { x:10;y:app.topPadding+8;symbol:"x";label:"关闭";tint:"white";onClicked:viewer.close() }
        Hit { anchors.right:parent.right;anchors.rightMargin:10;y:app.topPadding+8;symbol:"download";label:"保存";tint:"white";onClicked:{phone.savePreview();viewer.close()} }
        onClosed: { photo=""; phone.release() }
    }
    Rectangle {
        z:20;visible:!!note.text && !guard.locked
        anchors.bottom:parent.bottom;anchors.horizontalCenter:parent.horizontalCenter;anchors.bottomMargin:24
        height:note.implicitHeight+22;width:Math.min(parent.width-32,note.implicitWidth+36)
        radius:18;color:colors.ink
        Ink { id:note;anchors.centerIn:parent;width:parent.width-32;size:14;color:colors.panel;wrapMode:Text.Wrap;horizontalAlignment:Text.AlignHCenter }
        Timer { id:hideNote;interval:3000;onTriggered:note.text="" }
    }
    Rectangle {
        z:21;visible:!!chat.warning && !guard.locked
        anchors.left:parent.left;anchors.right:parent.right;anchors.top:parent.top
        height:alert.implicitHeight+18;color:colors.wash
        RowLayout {
            id:alert;width:parent.width-24;anchors.centerIn:parent
            Ink { Layout.fillWidth:true;text:chat.warning;wrapMode: Text.Wrap;color:colors.danger;size:14 }
            Hit { text:"知道了";onClicked:chat.acknowledge() }
        }
    }
    Component.onCompleted: { ready=true; see() }
}
