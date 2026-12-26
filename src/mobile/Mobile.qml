import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtCore

ApplicationWindow {
    id: app
    visible: true
    title: "CipherChat"
    color: guard.locked ? "#103f36" : session ? colors.panel : colors.canvas
    readonly property int appearance: guard.locked ? 2 : apple ? prefs.theme : colors.dark ? 2 : 1
    onAppearanceChanged:if(ready) phone.appearance(appearance)
    onActiveChanged:if(active && ready) phone.appearance(appearance)
    readonly property real sill: SafeArea.margins.bottom
    bottomPadding: Math.max(sill,phone.available>0 ? Math.ceil(height-phone.available/Screen.devicePixelRatio) : 0)
    property alias colors: colors
    property alias prefs: prefs
    property string section: "chats"
    property string scope: ""
    property bool searching: false
    property string page: ""
    property var trail: []
    property bool talking: false
    readonly property bool apple: phone.apple
    readonly property bool wide: width>=760 && (apple ? height>=520 : phone.available<=0 || phone.available/Screen.devicePixelRatio>=280)
    readonly property bool controls: session && !guard.locked && !sheet.visible && !confirm.visible && !viewer.visible
    readonly property rect keyboard: Qt.inputMethod.keyboardRectangle
    readonly property real inset: apple && Qt.inputMethod.visible && keyboard.width>=width*0.8
        && keyboard.y>0 && keyboard.y+keyboard.height>=height-2 ? Math.max(0,height-keyboard.y-bottomPadding) : 0
    property real slide: 0
    Behavior on slide { enabled:!edge.active; NumberAnimation { duration:colors.slide; easing.type:Easing.OutCubic } }
    signal findChat()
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
    Shortcut { sequence:"Ctrl+J"; enabled:app.controls && app.talking && !app.page; onActivated:app.compose() }
    property bool online: chat.state==="online"
    property bool session: false
    readonly property bool showing: apple && wide && width>=1130 && section==="chats" && talking &&
        ["info","verify","receipt","search"].includes(page)
    property bool activeChat: online && talking && !page && !guard.locked && active && !sheet.visible && !confirm.visible && !viewer.visible
    property string current: chat.peer ? (chat.groupSelected ? "g/" : "p/")+chat.peer : ""
    readonly property bool archived:!!chat.peer && chat.contactsReady && !chat.groupSelected && !chat.contact.username
    readonly property bool writable:online && (chat.groupSelected ? !!chat.group.canSend :
        chat.contactsReady && !archived && ["verified","unverified"].includes(chat.trust))
    readonly property string recipient:!chat.groupSelected && (!chat.title || chat.title===chat.peer) ?
        (archived ? "旧会话" : "正在同步…") : chat.title
    readonly property var duplicates: {
        const seen=new Set()
        const repeated=new Set()
        for (const person of chat.groupFriends) {
            const name=(person.name||"").trim().toLowerCase()
            if (seen.has(name)) repeated.add(name)
            seen.add(name)
        }
        return repeated
    }
    function handle(person) {
        if (!person?.username || !duplicates.has((person.name||"").trim().toLowerCase())) return ""
        return "@"+person.username
    }
    property var options: []
    property string heading
    property string snippet
    property var selection
    signal compose()
    property string question
    property string prompt
    property string action
    property bool destructive:false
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
    function blur() {
        rest.forceActiveFocus(Qt.OtherFocusReason)
        Qt.inputMethod.hide()
    }
    function navigate(key) {
        blur()
        if (!key) trail=[]
        else if (page && key!==page) trail=trail.concat(page)
        page=key
    }
    function pop() {
        blur()
        page=trail.length ? trail[trail.length-1] : ""
        trail=trail.slice(0,-1)
    }
    function home(tab) {
        if (phone.pending) phone.resume(true)
        if (!talking || tab!=="chats") scope=""
        searching=false
        trail=[]
        page=""
        talking=false
        section=tab
        chat.filter("",scope)
        blur()
    }
    function talk(id,group) {
        if (!id || !online) return
        searching=false
        if (group) chat.selectGroup(id)
        else chat.select(id)
        section="chats"
        trail=[]
        page=""
        talking=true
        see()
        blur()
    }
    function ask(title,text,button,fn,danger) {
        question=title; prompt=text; action=button; callback=fn
        destructive=danger!==false
        blur()
        confirm.open()
    }
    function menu(items,title,detail) {
        options=items
        selection=null
        heading=title||""
        snippet=detail||""
        blur()
        sheet.open()
    }
    function back(system) {
        if (viewer.visible) viewer.close()
        else if (confirm.visible) confirm.close()
        else if (sheet.visible) sheet.close()
        else if (phone.available>0 || (!system && Qt.inputMethod.visible)) blur()
        else if (guard.locked) phone.minimize()
        else if (page) pop()
        else if (!session && surface.item && surface.item.mode) surface.item.mode=0
        else if (talking) home("chats")
        else if (searching) searching=false
        else if (scope) scope=""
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
                drafts.clear(); page=""; trail=[];options=[];callback=null
                searching=false;scope="";chat.filter("")
                heading="";snippet="";prompt="";question="";selection=null
                hideNote.stop(); note.text=""
                Qt.inputMethod.hide()
            }
        }
    }
    Connections {
        target: phone
        function onBack() { app.back(true) }
        function onToast(text) { app.hint(text) }
        function onDisplay(source,name,previous,next) { viewer.show(source,name,previous,next) }
    }
    Connections {
        target: chat
        function onFeedback(text,file) {
            if (text!=="已另存一份" && text!=="已保存到本机") app.hint(text)
        }
        function onBanner(text) { if (app.active && !guard.locked) app.hint(text) }
        function onGroupSent(id,text,ok) {
            const name="g/"+id
            if (ok && app.drafts.get(name)===text) app.drafts.delete(name)
        }
        function onRoomCreated(room) { app.talk(room,true) }
        function onChanged() {
            if (chat.state==="online") app.session=true
            if (chat.state==="offline" && app.session) {
                app.session=false;app.scope=""
                app.home("chats"); drafts.clear(); sheet.close(); confirm.close(); viewer.close()
            }
        }
    }

    Item { id:rest }
    Route {
        id: surface
        anchors.fill: parent
        anchors.bottomMargin: app.inset
        swipe:app.page==="connection" ? app.slide : 0
        active: !guard.locked
        source: app.page==="connection" ? "Connection.qml" : app.session ? "Workspace.qml" :
                app.apple && !phone.host ? "Welcome.qml" : "SignIn.qml"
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
        width: parent.width
        readonly property real side: Math.max(0,(width-560)/2)
        height: Math.min(content.implicitHeight+30+app.sill,parent.height*0.8)
        dragMargin: 0
        modal:true
        focus:true
        Overlay.modal: Rectangle { color:"#6607141b" }
        enter: Transition { NumberAnimation { duration:app.colors.slide;easing.type:Easing.OutCubic } }
        exit: Transition { NumberAnimation { duration:app.colors.menu;easing.type:Easing.InQuad } }
        onClosed: {
            const fn=app.selection
            app.selection=null;app.heading="";app.snippet="";app.options=[]
            if (fn && !guard.locked && app.session) fn()
        }
        onAboutToShow: scroll.contentY=0
        padding:0
        background: Item {
            Rectangle {
                x:sheet.side;width:parent.width-2*sheet.side;height:parent.height
                color:colors.panel;topLeftRadius:26;topRightRadius:26
            }
        }
        contentItem: Item {
            MouseArea { width:sheet.side;height:parent.height;onClicked:sheet.close() }
            MouseArea { anchors.right:parent.right;width:sheet.side;height:parent.height;onClicked:sheet.close() }
            Flickable {
                id:scroll
                x:sheet.side+8;y:8;width:parent.width-2*x;height:Math.max(0,parent.height-app.sill-18)
                contentHeight:content.implicitHeight; clip:true
                Column {
                    id:content
                    width:parent.width
                    Item { width:parent.width;height:20
                        Rectangle { width:40;height:4;radius:2;color:colors.line;anchors.centerIn:parent }
                    }
                    Column {
                        visible:!!app.heading
                        width:parent.width;spacing:6;topPadding:5;bottomPadding:6
                        Ink { x:16;width:parent.width-32;text:app.heading;bold:true;size:17;color:colors.accent }
                        Ink {
                            visible:!!text;x:16;width:parent.width-32;text:app.snippet
                            size:14;color:colors.muted;wrapMode:Text.Wrap;maximumLineCount:2
                        }
                        Item { height:2;width:1 }
                        Rectangle { width:parent.width-28;x:14;height:1;color:colors.line }
                    }
                    Repeater {
                        model:app.options
                        delegate: ChoiceRow {
                            required property var modelData
                            tone:app.colors
                            width: parent.width
                            text: modelData[1]; symbol: modelData[0]; danger: !!modelData[3]; arrow:false
                            onClicked: { app.selection=modelData[2];sheet.close() }
                        }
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
        height:Math.min(dialog.implicitHeight+44,parent.height-32)
        modal:true;focus:true;padding:22
        enter: Transition {
            NumberAnimation { property:"scale";from:0.94;to:1;duration:app.colors.appear;easing.type:Easing.OutCubic }
            NumberAnimation { property:"opacity";from:0;to:1;duration:app.colors.menu }
        }
        exit: Transition { NumberAnimation { property:"opacity";to:0;duration:app.colors.press } }
        onClosed: app.callback=null
        background: Rectangle { color:colors.panel;radius:26 }
        onAboutToShow:confirmation.contentY=0
        contentItem:Flickable {
            id:confirmation
            clip:true;contentHeight:dialog.implicitHeight;boundsBehavior:Flickable.StopAtBounds
            ScrollBar.vertical:ScrollBar {}
            ColumnLayout {
                id:dialog;width:parent.width;spacing:16
                Ink { text:app.question;size:20;bold:true;wrapMode:Text.Wrap;Layout.fillWidth:true }
                Ink { text:app.prompt;wrapMode:Text.Wrap;Layout.fillWidth:true;color:colors.muted }
                Flow {
                    Layout.fillWidth:true;layoutDirection:Qt.RightToLeft;spacing:6
                    Hit { tone:app.colors;text:app.action;danger:app.destructive;soft:true;onClicked:{const fn=app.callback;confirm.close();if (fn) fn()} }
                    Hit { tone:app.colors;text:"取消";onClicked:confirm.close() }
                }
            }
        }
    }
    Gallery { id:viewer;ui:app }
    Rectangle {
        z:20;visible:!!note.text && !guard.locked
        anchors.bottom:parent.bottom;anchors.horizontalCenter:parent.horizontalCenter;anchors.bottomMargin:app.talking?78:24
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
    Component.onCompleted: {
        ready=true
        phone.appearance(appearance)
        see()
    }
}
