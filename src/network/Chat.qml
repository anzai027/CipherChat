import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtCore
import QtQuick.Dialogs as Native
ApplicationWindow {
    id: win
    visible: true
    width: 1140; height: 744
    readonly property bool compact: width < 960
    readonly property int inset: compact ? 14 : 24
    readonly property int railWidth: compact ? 54 : 66
    readonly property int rosterWidth: compact ? Math.max(216,Math.round(width*0.283)) : Math.max(280,Math.min(360,Math.round(width*0.254)))
    minimumWidth: 700; minimumHeight: 520
    readonly property string azure:chat.accounts && chat.azure ? chat.azure : ""
    readonly property bool localMode:Qt.application.arguments.indexOf("--local")>=0
    readonly property bool preset:!!azure && prefsNet.mode==="builtin" && prefsNet.address===azure && prefsNet.number===18443
    title:preset ? "CipherChat · Azure" : localMode ? "CipherChat · 本地测试" :
          azure ? "CipherChat · 自定义连接" : "CipherChat"
    readonly property var gate:typeof guard==="undefined" ? null : guard
    readonly property bool openSession:!gate || !gate.locked
    readonly property bool online:openSession && chat.state==="online"
    property bool ending:false
    Connections {
        target:win.gate
        function onSwitched() { win.openCreated=false; groupForm.saved=null; win.drafts.clear(); body.clear(); picker.close(); connection.close(); win.cancelFiles(); lightbox.hide() }
    }
    Shortcut { sequence:"Ctrl+L"; enabled:!!win.gate && win.gate.enabled; onActivated:win.gate.lock() }
    font.family: t.family
    font.pixelSize: t.body
    font.hintingPreference: Font.PreferVerticalHinting
    Settings { id: prefs; objectName:"localPreferences"; property int paper:1; property int alerts:2; property bool reduced:false; property bool night: false }
    property alias wallpaper: prefs.paper
    Native.FileDialog {
        id:portraitPicker
        property string key
        title:"选择仅在本机显示的头像"
        nameFilters:["图片 (*.png *.jpg *.jpeg)"]
        onAccepted:if (win.online && key) win.savePortrait(key,selectedFile)
    }
    property string photoError
    function savePortrait(key,url) {
        if (win.openSession && t.art) photoError=t.art.replace(key,url)
    }
    component PhotoTools: RowLayout {
        required property string account
        Layout.alignment:Qt.AlignHCenter
        Action {
            quiet:true; text:"设置本机头像"
            onClicked:{ win.photoError=""; portraitPicker.key=account; portraitPicker.open() }
        }
        Action {
            quiet:true; text:"还原"
            visible:!!t.art && t.art.revision>=0 && !!t.art.portrait(account)
            onClicked:win.savePortrait(account,"")
        }
    }
    component PhotoError: Caption {
        Layout.fillWidth:true; wrapMode:Text.Wrap; text:win.photoError; color:t.danger; visible:!!text
    }
    Settings {
        id: prefsNet; objectName:"connectionPreferences"
        location:chat.accounts ? chat.preferences : ""
        category:"connection"
        property string address:win.azure || "127.0.0.1"
        property int number:win.azure || win.localMode ? 18443 : 8443
        property string mode:"builtin"
        property string path:""
        property string username:""
    }
    readonly property bool bundled:chat.accounts && chat.bundled
    readonly property string certificate:prefsNet.mode==="custom" ? prefsNet.path :
                                         prefsNet.mode==="builtin" && bundled ? ":/trust/ca.pem" : ""
    function advanced() {
        host.text=chat.accounts && !win.certificate && prefsNet.address==="127.0.0.1" ? "" : prefsNet.address
        port.text=String(prefsNet.number)
        if (prefsNet.mode==="custom" || !win.bundled) custom.checked=true
        else built.checked=true
        ca.text=prefsNet.path
        connection.open()
    }
    Native.FileDialog {
        id:picker
        title:"选择管理员提供的公开证书"
        nameFilters:["公开证书 (*.pem *.crt *.cer)","所有文件 (*)"]
        onAccepted:ca.text=chat.accounts ? chat.local(selectedFile) : decodeURIComponent(selectedFile.toString().replace("file:///",""))
    }
    Sheet {
        id:connection; objectName:"connection"; anchors.centerIn:parent; modal:true; width:440; padding:22
        title:"连接设置"; guest:true
        onOpened:{ host.forceActiveFocus(); host.selectAll() }
        onClosed:access.focusField()
        contentItem:ColumnLayout {
            spacing:10
            RowLayout {
                spacing:10
                ColumnLayout {
                    Layout.fillWidth:true; spacing:6
                    Caption { text:"服务器地址" }
                    Field {
                        id:host; objectName:"address"; Layout.fillWidth:true; maximumLength:1024
                        enabled:chat.state==="offline"; placeholderText:"可粘贴含端口的地址"
                        Accessible.name:"服务器地址"; Accessible.description:addressIssue.text
                        readonly property var parts:chat.accounts ? chat.address(text) : ({host:text.trim(),port:0})
                        property var prior:null
                        onPartsChanged:{
                            if (!activeFocus) return
                            if (parts.port) {
                                if (host.prior===null) host.prior=port.text
                                port.text=String(parts.port)
                            } else if (host.prior!==null) {
                                port.text=host.prior
                                host.prior=null
                            }
                        }
                        onActiveFocusChanged:{
                            if (activeFocus) return
                            host.prior=null
                            if (parts.port) {
                                port.text=String(parts.port)
                                text=parts.host
                            }
                        }
                        onAccepted:{
                            if (!parts.host) return
                            if (parts.port && ca.visible) ca.forceActiveFocus()
                            else port.forceActiveFocus()
                        }
                    }
                }
                ColumnLayout {
                    spacing:6
                    Caption { text:"端口" }
                    Field {
                        id:port; objectName:"port"; Layout.preferredWidth:88
                        Accessible.name:"端口"; validator:IntValidator { bottom:1; top:65535 }
                        readonly property bool valid:acceptableInput && /^[0-9]{1,5}$/.test(text)
                        onActiveFocusChanged:if (activeFocus) selectAll()
                        onAccepted:if(ca.visible && valid) ca.forceActiveFocus()
                    }
                }
            }
            Caption {
                id:addressIssue; objectName:"addressIssue"
                visible:!!text; color:t.danger; Layout.fillWidth:true; wrapMode:Text.Wrap
                text:host.text.trim() && !host.parts.host ? "请核对地址和端口，不要填写网页链接。" :
                    !host.parts.port && !port.valid ? "端口应为 1 到 65535 之间的整数。" : ""
            }
            Caption { text:"信任证书"; Layout.topMargin:4 }
            Source { id:built; objectName:"builtin"; visible:!chat.accounts || win.bundled; text:"使用内置证书"; checked:true }
            Source { id:custom; objectName:"custom"; visible:built.visible; text:"选择本机证书" }
            RowLayout {
                visible:custom.checked || !built.visible
                Field {
                    id:ca; objectName:"path"; Layout.fillWidth:true; placeholderText:"选择证书文件"
                    onTextChanged:if (!win.bundled && text.trim()) custom.checked=true
                }
                Action { text:"浏览…"; onClicked:picker.open() }
            }
            Caption { Layout.fillWidth:true; wrapMode:Text.Wrap
                text:custom.checked ? "请向管理员核对地址和证书，切勿使用来源不明的文件。" :
                     win.bundled ? "连接时会自动核对服务器名称和证书。" : "恢复默认后，需要重新选择管理员提供的公开证书。" }
            RowLayout {
                Action { objectName:"defaults"; visible:!!win.azure || !!win.certificate || !chat.accounts; quiet:true; horizontalPadding:0; text:win.azure?"恢复 Azure":"恢复默认"; onClicked:{
                    host.text=win.azure || "127.0.0.1"; port.text=win.azure || win.localMode ? "18443" : "8443"
                    built.checked=true
                    ca.clear()
                } }
                Item { Layout.fillWidth:true }
                Action { text:"取消"; quiet:true; onClicked:connection.reject() }
                Action {
                    objectName:"apply"; primary:true; text:"保存"
                    enabled:host.enabled && !!host.parts.host && (port.valid || !!host.parts.port) && (!custom.checked || !!ca.text.trim())
                    onClicked:{
                        if (!enabled) return
                        password.clear(); recovery.clear()
                        prefsNet.address=host.parts.host; prefsNet.number=host.parts.port || Number(port.text)
                        prefsNet.mode=custom.checked?"custom":"builtin"; prefsNet.path=ca.text.trim()
                        prefsNet.sync(); connection.accept()
                    }
                }
            }
        }
    }
    Sheet {
        id:handoff; objectName:"changeDevice"; guest:true; modal:true; anchors.centerIn:parent; width:410
        title:"确认更换登录设备？"; confirm:true; destructive:true; acceptText:"更换设备"
        ready:win.openSession && win.recovering && host.enabled && !!win.certificate &&
              !!user.text.trim() && !!password.text && recovery.text.trim().length===32
        ColumnLayout {
            width:parent.width; spacing:8
            Heading { text:"@"+user.text.trim(); elide:Text.ElideRight; Layout.fillWidth:true; font.pixelSize:t.body }
            Caption {
                Layout.fillWidth:true; wrapMode:Text.Wrap; lineHeight:1.2
                text:"原设备会退出登录。旧聊天记录、待收消息和核验结果不会转入新设备。好友需要重新确认你的身份。"
            }
        }
        onAccepted:{
            if (!ready) return
            chat.recoverAccount(prefsNet.address,prefsNet.number,win.certificate,user.text,password.text,recovery.text)
            password.clear(); recovery.clear()
        }
    }
    readonly property var info:chat.secure ? chat.security || ({}) : ({})
    readonly property var preferences:prefs
    property alias securityOpen:configuration.audit
    Binding { target:chat.secure ? chat : null; property:"notification"; value:prefs.alerts }
    function inform(message,notification=false,file="") {
        if (win.openSession && chat.state==="online" && message) {
            toast.notification=notification
            toast.file=file
            toast.text=notification ? message.replace(/[\r\n\u2028\u2029]+/g," ") : message
            toastTimer.restart()
        }
    }
    Connections {
        target:chat; ignoreUnknownSignals:true
        function onBanner(text) { if (prefs.alerts!==3) win.inform(text,true) }
        function onFeedback(text,file) {
            if (!file || !stream.showsFile(file)) win.inform(text,false,file)
        }
    }
    Timer { id:toastTimer; interval:3200; onTriggered:toast.text="" }
    Label {
        id:toast; objectName:"feedback"
        property bool notification:false
        property string file
        readonly property bool shown:!!file && stream.showsFile(file)
        readonly property bool active:!!text && !shown && win.openSession && chat.state==="online" &&
            !memberDialog.visible && !details.visible && !lightbox.visible
        onShownChanged:if (shown) Qt.callLater(dismiss)
        function dismiss() { if (shown) text="" }
        readonly property bool chatting:active && win.page==="chat" && !!chat.peer
        readonly property bool snippet:chatting && notification
        readonly property bool docked:chatting && (toast.snippet || implicitWidth<=Math.min(260,pages.width-320))
        visible:active
        parent:docked ? noticeDock : chatting ? noticeBand : win.contentItem
        z:105
        x:chatting ? Math.round((parent.width-width)/2) : Math.round(pages.x+(pages.width-width)/2)
        y:chatting ? Math.round((parent.height-height)/2) : Math.max(12,parent.height-height-44)
        padding:8; leftPadding:13; rightPadding:13; font.pixelSize:t.caption
        width:Math.min(implicitWidth,toast.snippet ? Math.max(112,Math.min(320,pages.width-316)) : pages.width-32)
        wrapMode:toast.snippet ? Text.NoWrap : Text.Wrap; maximumLineCount:toast.snippet ? 1 : 3; elide:Text.ElideRight
        color:docked ? t.ink : t.panel; textFormat:Text.PlainText
        background:Rectangle { radius:12; color:toast.docked ? t.wash : t.ink }
        onTextChanged: {
            if (toast.text) appear.restart()
            else file=""
        }
        NumberAnimation { id:appear; target:toast; property:"opacity"; from:0.4; to:1; duration:t.hover; easing.type:t.curve }
    }
    header:Rectangle {
        objectName:"safetyAlert"
        visible:win.openSession && chat.secure && chat.state==="online" && !!chat.warning
        implicitHeight:warning.implicitHeight+12
        color:t.dark ? "#4b2528" : "#fff1ec"
        RowLayout {
            id:warning
            x:20; y:6; width:parent.width-34; spacing:12
            Glyph { symbol:"alert"; tint:t.danger; Layout.preferredWidth:22; Layout.preferredHeight:22 }
            Label {
                Layout.fillWidth:true; color:t.danger; textFormat:Text.PlainText; wrapMode:Text.Wrap
                font.weight:t.bold; text:chat.secure ? chat.warning : ""
            }
            Action { objectName:"acknowledge"; text:"知道了"; quiet:true; onClicked:chat.acknowledge() }
        }
    }
    readonly property bool systemReduced: typeof reducedMotion!=="undefined" && reducedMotion
    readonly property var motion: t
    component Sheet: Dialog {
        id:sheet
        property bool side:false
        property bool guest:false
        property bool confirm:false
        property bool destructive:false
        property bool ready:true
        property string acceptText:"确定"
        readonly property real reveal:opacity
        padding:20
        topPadding:8
        bottomPadding:confirm ? 10 : 20
        spacing:0
        focus:true
        onOpened:if (!activeFocus && contentItem) contentItem.forceActiveFocus()
        popupType:Popup.Item
        margins:side ? -1 : 12
        closePolicy:Popup.CloseOnEscape | Popup.CloseOnPressOutside
        scale:side ? 1 : 0.966+0.034*reveal
        opacity:0
        enter:Transition {
            NumberAnimation { property:"opacity"; from:0; to:1; duration:sheet.side ? t.slide : t.popup; easing.type:t.curve }
        }
        exit:guest || (win.online && !win.ending) ? dismissing : null
        property Transition dismissing:Transition {
            NumberAnimation { property:"opacity"; to:0; duration:sheet.side ? t.appear : t.menu; easing.type:Easing.InCubic }
        }
        Overlay.modal:Rectangle {
            color:t.veil
            Behavior on opacity { NumberAnimation { duration:t.menu; easing.type:t.curve } }
        }
        background:Rectangle {
            radius:sheet.side ? 0 : t.dialog
            color:t.panel
            Rectangle { anchors.fill:parent; anchors.margins:-1; radius:parent.radius; color:t.shadow; z:-1 }
        }
        header:Item {
            visible:!!sheet.title
            implicitHeight:visible ? 58 : 0
            Heading {
                anchors.left:parent.left; anchors.leftMargin:20
                anchors.verticalCenter:parent.verticalCenter
                width:parent.width-76; elide:Text.ElideRight
                text:sheet.title; font.pixelSize:17
            }
            Icon {
                anchors.right:parent.right; anchors.rightMargin:12; anchors.verticalCenter:parent.verticalCenter
                text:"关闭"; symbol:"x"; size:19
                onClicked:sheet.reject()
            }
        }
        footer:Item {
            visible:sheet.confirm
            implicitHeight:visible ? 62 : 0
            Row {
                anchors.right:parent.right; anchors.rightMargin:20; y:7; spacing:8
                Action { text:"取消"; quiet:true; onClicked:sheet.reject() }
                Action {
                    objectName:"confirmSheet"; text:sheet.acceptText; primary:!sheet.destructive; danger:sheet.destructive
                    enabled:sheet.ready && win.openSession
                    onClicked:sheet.accept()
                }
            }
        }
    }
    property alias night: prefs.night
    readonly property var colors:t
    readonly property bool simplified:t.reduced
    Theme { id:t; objectName:"chatColors"; dark:prefs.night; art:chat.accounts ? chat.art : null; reduced:prefs.reduced || win.systemReduced }
    background: Rectangle { color:t.canvas }
    palette.window:t.panel
    palette.highlightedText:t.solidText
    component Icon: Tool { theme:t }
    property Menu activeMenu:null
    function cancelMenu() {
        const list=activeMenu
        if (!list) return
        list.enabled=false
        list.dismiss()
    }
    onOpenSessionChanged:if (!openSession) cancelMenu()
    component PopupList: Menu {
        id:menu
        onAboutToShow:win.activeMenu=menu
        onVisibleChanged:if (!visible) enabled=true
        onAboutToHide:if (win.activeMenu===menu) win.activeMenu=null
        function near(item) { popup(item,Math.max(item.width-width, -item.mapToItem(null,0,0).x+8),item.height+3) }
        width:218; padding:6; margins:8; spacing:0
        modal:true; dim:false; focus:true
        popupType:Popup.Item
        closePolicy:Popup.CloseOnEscape | Popup.CloseOnPressOutside
        transformOrigin:Item.Top
        enter:Transition {
            NumberAnimation { property:"opacity"; from:0; to:1; duration:t.menu; easing.type:t.curve }
            NumberAnimation { property:"scale"; from:0.957; to:1; duration:t.menu; easing.type:t.curve }
        }
        exit:menu.enabled ? fadeOut : null
        property Transition fadeOut:Transition {
            NumberAnimation { property:"opacity"; to:0; duration:t.press; easing.type:t.curve }
        }
        background:Rectangle {
            radius:12; color:t.panel; border.color:t.line
            Rectangle { z:-1; x:-3; y:2; width:parent.width+6; height:parent.height+4; color:t.shadow; radius:15 }
            Rectangle { z:-1; x:-1; y:1; width:parent.width+2; height:parent.height+2; color:t.shadow; radius:13 }
        }
    }
    component Choice: MenuItem {
        id:choice
        required property string symbol
        property bool danger:false
        property bool separate:false
        readonly property int extra:separate ? 9 : 0
        implicitHeight:visible ? 36+extra : 0
        enabled:visible
        hoverEnabled:true
        leftPadding:11; rightPadding:9; topPadding:extra; bottomPadding:0
        Accessible.name:text
        contentItem:RowLayout {
            spacing:11
            Glyph { symbol:choice.symbol; tint:choice.danger ? t.danger : t.icon; Layout.preferredWidth:18; Layout.preferredHeight:18 }
            Label { Layout.fillWidth:true; text:choice.text; color:choice.danger ? t.danger : t.ink
                textFormat:Text.PlainText; elide:Text.ElideRight; font.pixelSize:t.body }
        }
        background:Item {
            Rectangle { y:4; visible:choice.separate; x:7; width:parent.width-14; height:1; color:t.line }
            Rectangle {
                y:choice.extra; width:parent.width; height:parent.height-y; radius:7
                color:choice.highlighted || choice.hovered ?
                    (choice.danger ? Qt.alpha(t.danger,0.10) : t.wash) : Qt.alpha(choice.danger ? t.danger : t.wash,0)
                Behavior on color { enabled:!t.switching; ColorAnimation { duration:t.press; easing.type:t.curve } }
            }
        }
    }
    component Command: ItemDelegate {
        id:cmd
        required property string symbol
        property bool danger:false
        Layout.fillWidth:true
        implicitHeight:41
        hoverEnabled:true
        contentItem:RowLayout {
            spacing:12
            Glyph { symbol:cmd.symbol; tint:cmd.danger ? t.danger : t.icon; Layout.preferredWidth:19; Layout.preferredHeight:19 }
            Label { text:cmd.text; color:cmd.danger ? t.danger : t.ink; Layout.fillWidth:true; elide:Text.ElideRight; textFormat:Text.PlainText }
            Glyph { symbol:"chevron-right"; tint:t.muted; Layout.preferredWidth:15; Layout.preferredHeight:15 }
        }
        background:Rectangle {
            color:cmd.down ? t.pressed : cmd.visualFocus || cmd.hovered ? t.over : Qt.alpha(t.over,0); radius:t.corner
            Behavior on color { enabled:!t.switching; ColorAnimation { duration:t.hover; easing.type:t.curve } }
        }
    }
    Sheet {
        id:relation
        title:operation==="block" ? "确认加入黑名单？":"确认移除好友？"
        property string account
        property string operation
        objectName:"relation"; anchors.centerIn:parent; modal:true; width:360
        confirm:true; destructive:true; acceptText:operation==="block" ? "加入黑名单" : "移除好友"
        Caption { text:details.person.name || ""; width:parent.width; wrapMode:Text.Wrap }
        function ask(op) { account=details.person.account; operation=op; details.close(); open() }
        onAccepted:if (win.openSession && chat.state==="online") chat.relate(account,operation)
    }
    function showInfo() {
        if (chat.accounts && chat.peer) {
            if (win.inGroup) memberDialog.open()
            else if (chat.contact.account) details.open()
        }
    }
    palette.windowText: t.ink; palette.text: t.ink; palette.buttonText: t.ink
    palette.base: t.panel; palette.button: t.panel; palette.highlight: t.accent
    palette.placeholderText: t.muted
    property string page: "chat"
    readonly property int pending:chat.accounts && chat.state==="online" ? chat.requests.filter(x=>x.incoming).length : 0
    readonly property bool inGroup: chat.accounts && chat.groupSelected
    readonly property bool alone:inGroup && !!chat.group.joined && !chat.group.blocked && (chat.group.members||[]).length===1
    property bool openCreated:false
    readonly property bool canAttach: chat.accounts && chat.attachments && chat.state==="online" && !!chat.peer &&
                                      (win.inGroup ? !!chat.group.canSend : chat.trust==="verified")
    property string dropError
    DropArea {
        id: landing
        anchors.fill: parent; z: 100
        enabled: win.openSession && chat.accounts && win.page==="chat" && chat.state==="online" && !batch.visible
        property string target
        property string label
        property string issue
        property var files: []
        onEntered: event => {
            toast.text=""
            win.dropError=""
            target=chat.destination()
            label=chat.title
            files=event.urls
            issue=!target ? "请先选择聊天对象并核验身份" :
                  chat.fileBusy || chat.fileRetry ? "请先完成当前传输" : chat.checkFiles(files)
        }
        onDropped: event => {
            if (issue || !target || target!==chat.destination() || chat.fileBusy || chat.fileRetry) {
                win.dropError=issue || "聊天对象或身份已变，请重新拖入"
                return
            }
            files=event.urls
            event.accept(Qt.CopyAction)
            if (files.length>1) batch.open()
            else chat.submitFiles(files,target)
        }
        Rectangle {
        objectName:"dropShade"
        anchors.fill:parent; visible:opacity>0; opacity:landing.containsDrag ? 1 : 0
        Behavior on opacity { NumberAnimation { duration:motion.select; easing.type:t.curve } }
        color:Qt.alpha(t.canvas,0.95)
        Rectangle {
            anchors.fill:parent; anchors.margins:16; color:"transparent"
            border.width:2; border.color:landing.issue ? t.warning : t.accent; radius:t.dialog
        }
            Column {
                anchors.centerIn:parent; spacing:12
            Glyph { anchors.horizontalCenter:parent.horizontalCenter; width:44; height:44
                symbol:landing.issue ? "alert" : "upload"; tint:landing.issue ? t.warning : t.accent }
                Heading { anchors.horizontalCenter:parent.horizontalCenter; text:landing.issue || "松开以发送文件" }
                Label { width:Math.min(win.width-80,400); horizontalAlignment:Text.AlignHCenter; elide:Text.ElideRight; textFormat:Text.PlainText
                    text:landing.label+"  ·  "+landing.files.length+" 个文件" }
            }
        }
    }
    Sheet {
        id:batch; objectName:"confirmFiles"; anchors.centerIn:parent; modal:true; width:380
        title:"确认发送附件"
        confirm:true; acceptText:"发送"
        ready:win.canAttach && !chat.fileBusy && !chat.fileRetry && landing.target===chat.destination()
        contentItem:ColumnLayout {
            spacing:12
            Label { Layout.fillWidth:true; textFormat:Text.PlainText; wrapMode:Text.Wrap
                text:"向 "+landing.label+" 发送 "+landing.files.length+" 个文件？" }
            ListView {
                clip:true; Layout.fillWidth:true; Layout.preferredHeight:Math.min(230,count*34)
                model:batch.visible ? landing.files : []
                ScrollBar.vertical:ScrollBar { width:5 }
                delegate:RowLayout {
                    required property var modelData
                    width:ListView.view.width; height:34
                    Glyph { symbol:"file"; tint:t.accent; Layout.preferredWidth:18; Layout.preferredHeight:18 }
                    Caption { Layout.fillWidth:true; elide:Text.ElideMiddle; font.pixelSize:t.caption
                        text:decodeURIComponent(String(modelData).split("/").pop()) }
                }
            }
            Caption { visible:!batch.ready; color:t.danger; text:"目标或身份已更改，请重新拖入。" }
        }
        onAccepted:if (win.openSession && landing.target===chat.destination()) chat.submitFiles(landing.files,landing.target)
    }
    Native.FileDialog {
        id:attachmentPicker; objectName:"chooseFile"
        property string target
        title: "选择要发送的文件"
        fileMode: Native.FileDialog.OpenFile
        onAccepted:if (win.online && target) chat.submitFiles([selectedFile],target)
    }
    Native.FileDialog {
        id: attachmentExport; objectName:"exportDialog"
        property string message
        property string destination
        function suggest(entry) {
            const info=chat.suggestion(entry.body)
            if (!info.url) return
            destination=chat.peer
            message=entry.id
            nameFilters=info.filters
            defaultSuffix=info.suffix
            selectedFile=info.url
            open()
        }
        title: "另存为 · 保存的文件不受聊天加密保护"
        fileMode: Native.FileDialog.SaveFile
        onAccepted:if (win.online && message && destination && destination===chat.peer) chat.saveFile(message,selectedFile)
    }
    function cancelFiles() {
        attachmentPicker.target=""
        attachmentExport.destination=""
        attachmentExport.message=""
        portraitPicker.key=""
        attachmentPicker.close()
        attachmentExport.close()
        scanFile.close()
        portraitPicker.close()
    }
    Sheet {
        id:lightbox; objectName:"imageViewer"
        anchors.centerIn:parent
        property real factor:zoom
        Behavior on factor { enabled:lightbox.opened; NumberAnimation { duration:t.appear; easing.type:t.curve } }
        width:Math.min(win.width-64,Math.max(326,Math.round(preview.sourceSize.width*factor)+52))
        height:Math.min(win.height-56,Math.max(198,Math.round(preview.sourceSize.height*factor)+146))
        Shortcut { sequences:[StandardKey.ZoomIn]; enabled:lightbox.opened; onActivated:lightbox.zoom=2 }
        Shortcut { sequences:[StandardKey.ZoomOut]; enabled:lightbox.opened; onActivated:lightbox.zoom=1 }
        modal:true
        property int zoom:1
        property string dataUrl
        property string sizeLabel
        function showImage(note) {
            if (!win.online || !note.fileSource || !(note.fileVerified || (note.mine && note.fileLocal))) return
            title=note.body
            toast.text=""
            zoom=1
            sizeLabel=t.sizeLabel(note.bytes)
            dataUrl=note.fileSource
            open()
        }
        function hide() { dataUrl=""; title=""; close() }
        onClosed:{dataUrl="";title="";sizeLabel=""}
        contentItem:ColumnLayout {
            spacing:8
            Rectangle {
                Layout.fillWidth:true; Layout.fillHeight:true; radius:t.corner; color:t.canvas
                Image {
                    id:preview; objectName:"previewPixels"
                    anchors.centerIn:parent; width:Math.min(parent.width,Math.round(sourceSize.width*lightbox.factor))
                    height:Math.min(parent.height,Math.round(sourceSize.height*lightbox.factor))
                    source:lightbox.dataUrl; fillMode:Image.PreserveAspectFit; cache:false; smooth:true
                }
                TapHandler { onDoubleTapped:lightbox.zoom=lightbox.zoom===1 ? 2 : 1 }
            }
            RowLayout {
                spacing:4
                Caption { Layout.fillWidth:true; elide:Text.ElideRight; text:"图片预览 · "+lightbox.sizeLabel }
                Icon { text:"缩小"; symbol:"minus"; objectName:"zoomOut"; enabled:lightbox.zoom>1; opacity:enabled ? 1 : 0.4
                    onClicked:lightbox.zoom=1 }
                Caption { text:lightbox.zoom*100+"%"; color:t.ink; horizontalAlignment:Text.AlignHCenter; Layout.preferredWidth:42 }
                Icon { text:"放大"; symbol:"plus"; objectName:"zoomIn"; enabled:lightbox.zoom<2; opacity:enabled ? 1 : 0.4
                    onClicked:lightbox.zoom=2 }
            }
        }
    }
    function showDelivery(id) {
        if (!win.openSession || !chat.secure || chat.state!=="online" || !id) return
        chat.groupDetails(id)
        if (chat.messageInfo.mark) deliveryDialog.open()
    }
    property bool signup: false
    property bool recovering: false
    onRecoveringChanged:if(chat.accounts) chat.resetForm()
    onSignupChanged:if(chat.accounts) chat.resetForm()
    onPageChanged: {
        cancelMenu()
        toast.text=""
        if (page==="servers") {
            configuration.browse("devices")
            page="settings"
            return
        }
        if (page!=="settings" && configuration) configuration.browse("general")
        if (page==="settings" && chat.secure) chat.audit()
        chat.reading = page === "chat" && win.active
        if (page!=="chat") { dropError=""; openCreated=false }
    }
    component Source: RadioButton {
        id:source
        implicitHeight:34; leftPadding:28; hoverEnabled:true
        contentItem:Label { text:source.text; verticalAlignment:Text.AlignVCenter; color:t.ink }
        indicator:Rectangle {
            x:2; anchors.verticalCenter:parent.verticalCenter
            width:18; height:18; radius:9; color:"transparent"
            border.color:source.checked || source.hovered || source.visualFocus ? t.accent : t.muted
            border.width:source.visualFocus ? 2 : 1
            Rectangle {
                anchors.centerIn:parent; width:10; height:10; radius:5; color:t.solid
                scale:source.checked ? 1 : 0
                Behavior on scale { NumberAnimation { duration:t.hover; easing.type:t.curve } }
            }
        }
    }
    component Check: CheckBox {
        id:check
        implicitHeight:34; leftPadding:31; hoverEnabled:true
        indicator:Rectangle {
            x:4; anchors.verticalCenter:parent.verticalCenter; width:18; height:18; radius:5
            color:check.checked ? t.solid : Qt.alpha(t.solid,0)
            border.color:check.checked ? t.solid : check.visualFocus || check.hovered ? t.accent : t.muted
            Behavior on color { enabled:!t.switching; ColorAnimation { duration:t.hover; easing.type:t.curve } }
            Glyph { symbol:"tick"; tint:t.solidText; anchors.centerIn:parent; width:15; height:15
                opacity:check.checked ? 1 : 0; Behavior on opacity { NumberAnimation { duration:t.hover } } }
        }
        background:Rectangle { radius:t.corner; color:check.hovered || check.visualFocus ? t.over : "transparent" }
        contentItem:Label { text:check.text; textFormat:Text.PlainText; color:t.ink; verticalAlignment:Text.AlignVCenter; elide:Text.ElideRight }
    }
    onActiveChanged: {
        chat.reading = page === "chat" && win.active
        if (win.active && toast.notification) toast.text=""
    }
    component Caption: Label { color: t.muted; font.pixelSize:t.small; textFormat: Text.PlainText }
    component Heading: Label { color: t.ink; font.pixelSize:t.heading; font.weight:t.bold; textFormat:Text.PlainText }
    component Action: Press { t:win.colors }
    component Field: Entry { t:win.colors }
    component Lookup: Field {
        id:lookup
        property ListView results:null
        property string hint
        readonly property bool choosing:activeFocus && !!text.trim() && !!results && results.count>0
        leftPadding:36; rightPadding:32
        maximumLength:256
        signal reset()
        signal chosen(int row)
        function first() {
            results.forceLayout()
            results.currentIndex=results.count ? 0 : -1
            results.positionViewAtBeginning()
        }
        function focusSearch() { forceActiveFocus(); selectAll() }
        function dismiss() { clear(); reset(); forceActiveFocus() }
        function move(amount) {
            results.currentIndex=Math.max(0,Math.min(results.count-1,results.currentIndex+amount))
            results.positionViewAtIndex(results.currentIndex,ListView.Contain)
        }
        Keys.onPressed:event=>{
            if (inputMethodComposing || !results) return
            if (choosing && (event.key===Qt.Key_Menu || (event.key===Qt.Key_F10 && event.modifiers===Qt.ShiftModifier))) {
                results.forceLayout()
                if (results.currentItem) results.currentItem.showMenu()
                event.accepted=true
                return
            }
            if (event.modifiers!==Qt.NoModifier) return
            if (event.key===Qt.Key_Escape && text) dismiss()
            else if (event.key===Qt.Key_Escape && win.page==="chat" && body.visible) body.forceActiveFocus()
            else if (choosing && (event.key===Qt.Key_Down || event.key===Qt.Key_Up)) move(event.key===Qt.Key_Down ? 1 : -1)
            else return
            event.accepted=true
        }
        onAccepted:if (!inputMethodComposing && results && text.trim())
            chosen(Math.max(0,results.currentIndex))
        Glyph { x:11; anchors.verticalCenter:parent.verticalCenter; width:17; height:17; symbol:"search"; tint:lookup.activeFocus?t.accent:t.muted }
        Icon {
            anchors.right:parent.right; anchors.verticalCenter:parent.verticalCenter
            visible:lookup.length>0
            symbol:"x"; size:16; implicitWidth:32; implicitHeight:32; text:"清除搜索"
            onClicked:lookup.dismiss()
        }
        Label {
            visible:!!lookup.hint && !lookup.text && !lookup.activeFocus && lookup.width>250 && lookup.hovered
            anchors.right:parent.right; anchors.rightMargin:11; anchors.verticalCenter:parent.verticalCenter
            text:lookup.hint; font.pixelSize:t.small; color:t.muted
        }
    }
    readonly property bool searchable:openSession && chat.accounts && chat.state==="online" &&
        (page==="chat" || page==="contacts") && !body.inputMethodComposing &&
        !friends.inputMethodComposing && !searchBox.inputMethodComposing && !query.inputMethodComposing
    function searchShortcut(log) {
        for (let item=activeFocusItem; item; item=item.parent)
            if (item===win.Overlay.overlay) return
        if (page==="contacts") friends.focusSearch()
        else if (log && chat.peer && (!inGroup || !chat.group.invited)) historyDialog.open()
        else searchBox.focusSearch()
    }
    Shortcut { id:globalSearch; sequence:"Ctrl+K"; enabled:win.searchable; onActivated:win.searchShortcut(false) }
    Shortcut { id:localSearch; sequence:"Ctrl+F"; enabled:win.searchable; onActivated:win.searchShortcut(true) }
    property string previousPeer
    readonly property var drafts:new Map()
    property int draftRevision:0
    function talk(account) {
        if (chat.peer!==account || win.inGroup) chat.select(account)
        win.page="chat"
        body.forceActiveFocus()
    }
    function changePeer(key) {
        if (previousPeer===key) return
        openCreated=false
        if (body.inputMethodComposing) Qt.inputMethod.reset()
        if (previousPeer) {
            cancelMenu()
            cancelFiles()
            drafts.delete(previousPeer)
            if (body.text && body.length<=8192 && win.openSession && chat.state==="online") {
                if (drafts.size>=64) drafts.delete(drafts.keys().next().value)
                drafts.set(previousPeer,body.text)
            }
            details.close(); memberDialog.close(); historyDialog.close(); lightbox.hide()
            safety.close(); deliveryDialog.close(); conversationTools.close()
            clearDialog.close(); relation.close(); groupConfirm.close(); resendGroup.close()
        }
        previousPeer=key
        toast.text=""
        body.text=drafts.get(key) || ""
        body.cursorPosition=body.length
        if (drafts.delete(key) || drafts.size) ++draftRevision
        anchor.cancel()
        stream.follow=true
        stream.settle()
        switcher.restart()
    }
    Connections { target: chat
        function onCandidates(accounts) {
            if (!groupForm.visible || !groupForm.choosing) return
            groupForm.checkedIds=accounts
            if (groupForm.mode==="create" && groupForm.saved)
                groupForm.selected=groupForm.saved.ids.filter(id=>accounts.includes(id) && groupForm.choices.some(p=>p.account===id))
            groupForm.loaded=true
        }
        function onRoomCreated(room) {
            if (!win.openCreated) return
            win.openCreated=false
            if (win.openSession && win.page==="chat" && chat.state==="online") chat.selectGroup(room)
        }
        ignoreUnknownSignals: true
        function onGroupSent(room, text, accepted) {
            if (!accepted) return
            if (win.inGroup && chat.peer===room && body.text===text) { body.clear(); stream.latest() }
            if (win.drafts.get("g/"+room)===text) { win.drafts.delete("g/"+room); ++win.draftRevision }
        }
        function onEndpoint(address, number, certificate, nickname) {
            prefsNet.address=address; prefsNet.number=number; prefsNet.mode="custom"; prefsNet.path=certificate; nick.text=nickname
        }
        function onChanged() {
            // 断线时先停用关闭动画，不等待其他绑定刷新。
            win.ending=chat.state!=="online"
            win.changePeer(chat.peer ? (chat.accounts && chat.groupSelected ? "g/" : "p/")+chat.peer : "")
            anchor.restore()
            if (chat.accounts && chat.state==="online" && chat.profile.username && prefsNet.username!==chat.profile.username) {
                prefsNet.username=chat.profile.username
                prefsNet.sync()
            }
            if (chat.state!=="online" || !win.openSession || (chat.secure && !chat.messageInfo.mark)) deliveryDialog.close()
            if (chat.state!=="online") {
                win.cancelMenu()
                win.cancelFiles()
                disableLock.close(); lockForm.close()
                toast.text=""; lightbox.hide()
                win.openCreated=false; groupForm.saved=null
                details.close(); memberDialog.close(); safety.close(); historyDialog.close()
                passwordDialog.close(); profileDialog.close(); groupForm.close(); batch.close(); rotation.close()
                clearDialog.close(); relation.close(); groupConfirm.close(); resendGroup.close()
            }
            if (chat.state==="offline") {
                if (searchBox.text) { searchBox.clear(); chat.filter("") }
                if (friends.text) friends.clear()
                if (find.text) find.clear()
                if (win.drafts.size) { win.drafts.clear(); ++win.draftRevision }
                if (body.text) body.clear()
            }
            if (chat.state === "online" && win.page === "login") { win.signup=false; win.recovering=false; win.page="chat" }
        }
    }
    Sheet {
        id:groupForm; objectName:"groupForm"; modal:true; anchors.centerIn:parent; width:Math.min(422,win.width-48)
        property string mode:"create"
        property var selected:[]
        property var checkedIds:[]
        property bool loaded:false
        property var saved:null
        readonly property bool choosing:mode!=="edit"
        readonly property bool adding:mode==="invite"
        readonly property string issue:chat.accounts && visible && !adding ? chat.groupIssue(groupName.text,groupAvatar.text) : ""
        readonly property var choices:{
            if (!visible || !choosing || !chat.accounts) return []
            if (!adding) return chat.groupFriends
            const skip=new Set(chat.group.offers || [])
            for (const m of chat.group.members || []) skip.add(m.account)
            return chat.groupFriends.filter(p=>!skip.has(p.account))
        }
        title:mode==="create" ? "创建群聊" : adding ? "邀请好友" : "编辑群资料"
        confirm:true; acceptText:mode==="create" ? "创建" : adding ? "邀请" : "保存"
        ready:!issue && (adding ? selected.length===1 : !!groupName.text.trim()) &&
              selected.every(id=>checkedIds.includes(id) && choices.some(p=>p.account===id))
        onAboutToShow:{
            win.openCreated=false
            loaded=false; selected=[]; checkedIds=[]; filterInvite.clear()
            groupName.text=mode==="edit" ? chat.group.name : mode==="create" && saved ? saved.name : ""
            groupAvatar.text=mode==="edit" ? chat.group.avatar || "" : mode==="create" && saved ? saved.icon : ""
            if (choosing) chat.prepareGroup()
        }
        onOpened:if (!adding) groupName.forceActiveFocus()
        onRejected:if (mode==="create") saved=null
        function check(id) {
            if (mode==="create") saved={name:groupName.text,icon:groupAvatar.text,ids:selected}
            close()
            memberDialog.close()
            win.talk(id)
            win.showInfo()
        }
        onAccepted:{
            if (!ready || !win.openSession || chat.state!=="online") return
            if (mode==="create") {
                saved=null; win.openCreated=true
                chat.createGroup(groupName.text,groupAvatar.text,selected)
            } else if (mode==="edit") chat.groupAction("edit","",groupName.text,groupAvatar.text)
            else if (selected.length) chat.groupAction("invite",selected[0])
        }
        contentItem:ColumnLayout {
            spacing:10
            RowLayout {
                visible:!groupForm.adding; Layout.fillWidth:true; spacing:14
                GroupAvatar {
                    t:win.colors; implicitWidth:54; implicitHeight:54; glyph:groupAvatar.text
                    key:groupForm.mode==="edit" ? "g/"+chat.peer : ""
                    faces:groupForm.mode==="edit" ? chat.group.faces || [] : []
                    name:groupName.text.trim() || "群"
                }
                ColumnLayout {
                    Layout.fillWidth:true; spacing:6
                    Field { id:groupName; objectName:"groupName"; Layout.fillWidth:true; maximumLength:48; placeholderText:"群名称" }
                    Field { id:groupAvatar; Layout.fillWidth:true; maximumLength:8; placeholderText:"头像符号（可选）" }
                }
            }
            Caption { visible:!!groupForm.issue; Layout.fillWidth:true; wrapMode:Text.Wrap; color:t.danger; text:groupForm.issue }
            RowLayout {
                visible:groupForm.choosing && !groupForm.adding
                Layout.fillWidth:true; Layout.topMargin:4
                Label { text:"邀请好友"; color:t.ink; font.weight:t.bold; Layout.fillWidth:true }
                Caption { text:groupForm.selected.length ? "已选 "+groupForm.selected.length+" / 19" : "可稍后邀请" }
            }
            Caption {
                visible:groupForm.choosing && !groupForm.choices.length
                Layout.fillWidth:true; wrapMode:Text.Wrap
                text:groupForm.adding ? "没有其他可邀请的好友" : "还没有好友。建群后可以随时邀请。"
            }
            Field {
                id:filterInvite; objectName:"filterInvite"
                visible:groupForm.choices.length>6; Layout.fillWidth:true; leftPadding:34
                placeholderText:"搜索好友"; maximumLength:48; font.pixelSize:t.caption
                Glyph { x:10; anchors.verticalCenter:parent.verticalCenter; symbol:"search"; width:17; height:17; tint:t.icon }
            }
            ListView {
                id:choicesList
                Layout.fillWidth:true
                readonly property int reserve:(groupForm.adding ? 165 : 322)+(filterInvite.visible ? 50 : 0)
                Layout.preferredHeight:52*Math.min(groupForm.choices.length,Math.max(2,Math.floor((win.height-reserve)/52)),5)
                visible:groupForm.choices.length>0; clip:true; boundsBehavior:Flickable.StopAtBounds
                model:{
                    const word=filterInvite.text.trim().toLowerCase()
                    if (!word) return groupForm.choices
                    return groupForm.choices.filter(p=>[p.name,p.username].join(" ").toLowerCase().includes(word))
                }
                Caption { anchors.centerIn:parent; visible:!choicesList.count; text:"没有匹配的好友" }
                ScrollBar.vertical:ScrollBar { width:5 }
                delegate:Check {
                    id:candidate; required property var modelData
                    readonly property bool verified:groupForm.checkedIds.includes(modelData.account)
                    objectName:verified ? "invitePerson" : "checkPerson"
                    width:ListView.view.width; height:52; text:modelData.name || "好友"; leftPadding:6; rightPadding:12
                    Accessible.name:text+(verified ? "" : "，去核验")
                    enabled:groupForm.loaded && (!verified || groupForm.adding || checked || groupForm.selected.length<19)
                    opacity:enabled ? 1 : 0.58
                    indicator:null
                    contentItem:RowLayout {
                        spacing:11
                        Avatar { t:win.colors; key:"p/"+candidate.modelData.account; name:candidate.text
                            implicitWidth:36; implicitHeight:36; glyph:candidate.modelData.avatar || "" }
                        Label { text:candidate.text; Layout.fillWidth:true; elide:Text.ElideRight; color:t.ink; textFormat:Text.PlainText }
                        Caption { visible:!candidate.verified; text:groupForm.loaded ? "去核验" : ""; color:t.accent }
                        Rectangle {
                            visible:candidate.verified; implicitWidth:20; implicitHeight:20; radius:10
                            color:candidate.checked ? t.solid : "transparent"
                            border.color:candidate.checked ? t.solid : t.muted
                            Glyph { symbol:"tick"; tint:t.solidText; anchors.centerIn:parent; width:15; height:15
                                scale:candidate.checked ? 1 : 0; Behavior on scale { NumberAnimation { duration:t.hover; easing.type:t.curve } } }
                        }
                    }
                    checked:groupForm.selected.includes(modelData.account)
                    onClicked:{
                        if (!verified) { groupForm.check(modelData.account); return }
                        const rest=groupForm.selected.filter(id=>id!==modelData.account)
                        groupForm.selected=checked ? (groupForm.adding ? [modelData.account] : rest.concat(modelData.account)) : rest
                    }
                }
            }
        }
    }
    Sheet {
        id:memberDialog; objectName:"members"
        side:true; modal:true; x:win.width-width*reveal; y:0; height:win.height
        width:Math.min(396,win.width-50)
        title:"群资料"
        readonly property bool joined:win.inGroup && !!chat.group.joined
        readonly property bool owner:joined && chat.group.role==="owner"
        readonly property bool editor:owner || (joined && chat.group.role==="admin")
        contentItem:ColumnLayout {
            spacing:10
            RowLayout {
                spacing:13; Layout.fillWidth:true
                GroupAvatar {
                    t:win.colors; key:"g/"+chat.peer; implicitWidth:54; implicitHeight:54
                    name:win.inGroup ? chat.title : ""; glyph:win.inGroup ? chat.group.avatar || "" : ""
                    faces:win.inGroup ? chat.group.faces || [] : []
                }
                ColumnLayout {
                    spacing:4; Layout.fillWidth:true
                    Heading { Layout.fillWidth:true; text:win.inGroup ? chat.title : ""; elide:Text.ElideRight; font.pixelSize:17 }
                    Caption { text:win.inGroup ? (chat.group.members||[]).length+" 位成员" : "" }
                }
                Icon {
                    symbol:"ellipsis"; text:"群聊操作"; objectName:"groupTools"
                    onClicked:roomOptions.near(this)
                    PopupList {
                        id:roomOptions; objectName:"groupActions"
                        Choice { symbol:"square-pen"; text:"编辑群资料"; visible:memberDialog.editor; onTriggered:{ groupForm.mode="edit"; groupForm.open() } }
                        Choice { symbol:"photo"; text:"选择本机群头像"; onTriggered:{ win.photoError=""; portraitPicker.key="g/"+chat.peer; portraitPicker.open() } }
                        Choice { symbol:"minus"; text:"还原群头像"; visible:!!t.art && t.art.revision>=0 && !!t.art.portrait("g/"+chat.peer); onTriggered:win.savePortrait("g/"+chat.peer,"") }
                        Choice { symbol:"sync"; text:"同步成员"; onTriggered:chat.groupAction("sync") }
                        Choice { symbol:"trash"; text:"清空本机记录"; separate:true; danger:true; onTriggered:clearDialog.ask() }
                        Choice { symbol:"exit"; text:memberDialog.owner ? "解散群聊" : "退出群聊"
                            visible:memberDialog.joined; danger:true
                            onTriggered:groupConfirm.ask(memberDialog.owner ? "dissolve" : "leave","",text,chat.title) }
                    }
                }
            }
            PhotoError {}
            RowLayout {
                Layout.fillWidth:true
                Icon { text:"搜索群聊记录"; symbol:"search"; onClicked:{ memberDialog.close(); historyDialog.open() } }
                Icon { visible:memberDialog.joined; text:win.inGroup && chat.group.pinned ? "取消置顶" : "置顶"
                    symbol:win.inGroup && chat.group.pinned ? "unpin" : "pin"; checked:win.inGroup && !!chat.group.pinned
                    onClicked:chat.settings(!chat.group.pinned,chat.group.muted) }
                Icon { visible:memberDialog.joined; text:win.inGroup && chat.group.muted ? "取消静音" : "静音"
                    symbol:win.inGroup && chat.group.muted ? "bell" : "bell-off"; checked:win.inGroup && !!chat.group.muted
                    onClicked:chat.settings(chat.group.pinned,!chat.group.muted) }
                Item { Layout.fillWidth:true }
                Action { objectName:"inviteFriend"; quiet:true; text:"邀请好友"; visible:memberDialog.editor; onClicked:{ groupForm.mode="invite"; groupForm.open() } }
            }
            RowLayout {
                Layout.fillWidth:true; spacing:8
                Glyph { symbol:"lock-keyhole"; tint:t.accent; Layout.preferredWidth:16; Layout.preferredHeight:16 }
                Caption { Layout.fillWidth:true; wrapMode:Text.Wrap
                    text:"群消息采用端到端加密。服务方可见成员和送达状态。" }
            }
            Rectangle { Layout.fillWidth:true; implicitHeight:1; color:t.line }
            RowLayout {
                Label { text:"群成员"; font.weight:t.bold; color:t.ink }
            }
            ListView {
                Layout.fillWidth:true; Layout.fillHeight:true; clip:true; spacing:2
                boundsBehavior:Flickable.StopAtBounds
                ScrollBar.vertical:ScrollBar { width:5 }
                model:win.inGroup ? (chat.group.members || []).concat(chat.group.pending || []) : []
                delegate:ItemDelegate {
                    id:member; objectName:waiting ? "pendingMember" : "groupMember"
                    required property var modelData
                    readonly property bool self:modelData.account===chat.profile.account
                    readonly property bool waiting:!!modelData.invited
                    readonly property bool manage:!self && !waiting && (memberDialog.owner ||
                        (memberDialog.editor && modelData.role==="member"))
                    readonly property string label:modelData.name || "群成员"
                    readonly property bool known:!waiting && !!modelData.contact
                    width:ListView.view.width; height:58
                    enabled:!self && (known || manage || (waiting && memberDialog.editor)); hoverEnabled:true; padding:5
                    Accessible.name:waiting ? "撤回发给"+label+"的邀请" : label
                    onClicked:{
                        if (waiting) change("cancel","撤回邀请")
                        else if (manage) tools.near(member)
                        else show()
                    }
                    function show() {
                        memberDialog.close()
                        win.talk(modelData.account)
                        win.showInfo()
                    }
                    Keys.onMenuPressed:tools.near(member)
                    function change(action,text) { groupConfirm.ask(action,modelData.account,text,label) }
                    background:Rectangle { radius:t.corner; color:member.hovered || member.visualFocus ? t.over : Qt.alpha(t.over,0)
                        Behavior on color { enabled:!t.switching; ColorAnimation { duration:t.hover; easing.type:t.curve } } }
                    contentItem:RowLayout {
                        spacing:12
                        Avatar { t:win.colors; key:"p/"+member.modelData.account; name:member.label; glyph:member.modelData.avatar || "" }
                        ColumnLayout {
                            Layout.fillWidth:true; spacing:3
                            Label { Layout.fillWidth:true; elide:Text.ElideRight; textFormat:Text.PlainText; color:t.ink
                                text:member.label+(member.self ? "（我）" : "") }
                            Caption { Layout.fillWidth:true; elide:Text.ElideRight
                                color:member.modelData.trust==="changed" ? t.danger : t.muted
                                text:member.waiting ? "等待接受邀请" : ({"owner":"群主","admin":"管理员","member":"成员","invited":"已邀请"}[member.modelData.role] || "成员")+
                                    (member.self ? "" : " · "+(member.modelData.trust==="verified" ? "设备已核验" :
                                      member.modelData.trust==="changed" ? "设备已变化" : "身份未核验")) }
                        }
                        Caption { visible:member.waiting && member.enabled; color:t.danger; text:"撤回邀请" }
                        Glyph { visible:member.enabled && !member.waiting; symbol:member.manage ? "ellipsis" : "chevron-right"; tint:t.icon; Layout.preferredWidth:18; Layout.preferredHeight:18 }
                    }
                    ContextMenu.menu:PopupList {
                        id:tools; objectName:"memberActions"
                        Choice { objectName:"cancelInvite"; symbol:"minus"; visible:member.waiting && memberDialog.editor; text:"撤回邀请"; danger:true; onTriggered:member.change("cancel",text) }
                        Choice { symbol:"shield-check"; visible:member.known; text:"好友资料与核验"; onTriggered:member.show() }
                        Choice { symbol:"users"; visible:member.manage && memberDialog.owner && member.modelData.role==="member"; text:"设为管理员"; onTriggered:member.change("promote",text) }
                        Choice { symbol:"users"; visible:member.manage && memberDialog.owner && member.modelData.role==="admin"; text:"撤销管理员"; onTriggered:member.change("demote",text) }
                        Choice { symbol:"sync"; visible:member.manage && memberDialog.owner && member.modelData.trust==="changed"; text:"更新已核验的设备"; onTriggered:member.change("replace",text) }
                        Choice { symbol:"user-round"; visible:member.manage && memberDialog.owner; danger:true; text:"转让群主"; onTriggered:member.change("transfer",text) }
                        Choice { symbol:"minus"; visible:member.manage; danger:true; text:"移出群聊"; onTriggered:member.change("remove",text) }
                    }
                }
            }
        }
    }
    Sheet {
        id: groupConfirm; modal:true; anchors.centerIn:parent; width:Math.min(400,win.width-48)
        objectName:"groupConfirm"; confirm:true
        property string operation
        property string target
        property string label
        title:label
        property string who
        property string room
        destructive:["remove","transfer","leave","dissolve","demote","cancel","replace"].includes(operation)
        acceptText:label
        function ask(op,id,action,name) {
            operation=op; target=id; label=action; who=name; room=chat.peer; open()
        }
        onAccepted:if(win.openSession && win.inGroup && chat.peer===room) chat.groupAction(operation,target)
        Caption {
            width:parent.width; wrapMode:Text.Wrap
            readonly property string subject:"「"+groupConfirm.who+"」"
            text:({
                remove:"移出后，"+subject+"将无法收到新的群消息。",
                transfer:"转让后，"+subject+"将成为新群主，你将成为普通成员。",
                leave:"退出"+subject+"后，你将无法收到新消息。本机记录会保留。",
                dissolve:"解散"+subject+"后，所有成员都无法再向这个群发送消息。此操作无法撤销。",
                promote:subject+"将可以编辑群资料、邀请好友和移除普通成员。",
                demote:subject+"将成为普通成员，不能再管理群聊。",
                cancel:"撤回后，"+subject+"将无法使用本次邀请入群。",
                replace:"请确认你已与"+subject+"核对新设备的安全号码。更新后，群消息将发往新设备。"
            })[groupConfirm.operation] || ""
        }
    }
    Sheet {
        id:deliveryDialog
        title:"消息详情"
        objectName:"delivery"
        anchors.centerIn:parent
        modal:true; width:Math.min(group ? 394 : 346,win.width-38)
        readonly property var message:chat.secure ? chat.messageInfo : ({})
        readonly property bool group:!!message.group
        readonly property string mark:message.mark || "unknown"
        readonly property bool confirmed:["saved","double","read"].includes(mark)
        onClosed:if (chat.secure) chat.groupDetails("")
        contentItem:ColumnLayout {
            spacing:11
            RowLayout {
                Layout.fillWidth:true
                Avatar {
                    visible:!deliveryDialog.group; t:win.colors
                    key:"p/"+chat.peer; name:chat.secure ? chat.title || "" : ""
                    glyph:chat.accounts ? chat.contact.avatar || "" : ""
                }
                GroupAvatar {
                    visible:deliveryDialog.group; t:win.colors
                    key:"g/"+chat.peer; name:chat.secure ? chat.title || "" : ""
                    glyph:win.inGroup ? chat.group.avatar || "" : ""
                    faces:win.inGroup ? chat.group.faces || [] : []
                }
                ColumnLayout {
                    Layout.fillWidth:true; spacing:4
                    Heading { Layout.fillWidth:true; elide:Text.ElideRight; font.pixelSize:16; text:chat.secure ? chat.title : "" }
                    Caption {
                        objectName:"dispatchTime"; Layout.fillWidth:true; wrapMode:Text.Wrap
                        text:deliveryDialog.message.sent ?
                              (deliveryDialog.confirmed || deliveryDialog.group ? "发送时间" : "尝试发送")+"    "+deliveryDialog.message.sent :
                              "发送时间未提供"
                    }
                }
            }
            Rectangle { Layout.fillWidth:true; implicitHeight:1; color:t.line }
            RowLayout {
                id:deliveryRow
                visible:!deliveryDialog.group
                readonly property bool arrived:!!deliveryDialog.message.delivered
                readonly property bool read:!!deliveryDialog.message.read
                Layout.fillWidth:true; Layout.preferredHeight:30; spacing:8
                MessageStatus {
                    id:step
                    t:win.colors; mark:deliveryRow.arrived ? "double" : deliveryDialog.mark
                    animate:false; interactive:false
                }
                Label {
                    objectName:"arrivedAt"; text:step.label
                    color:step.trouble ? t.danger : t.ink
                    Layout.fillWidth:true; Layout.preferredWidth:1; wrapMode:Text.Wrap
                }
                Glyph {
                    visible:deliveryRow.read
                    symbol:"ticks"; Layout.preferredWidth:21; Layout.preferredHeight:21
                    tint:t.read
                }
                Label {
                    objectName:"readAt"
                    visible:deliveryDialog.confirmed
                    text:deliveryRow.read ? "已读" : deliveryRow.arrived ? "尚未确认已读" : "尚未确认送达"
                    color:deliveryRow.read ? t.ink : t.muted
                    font.pixelSize:deliveryRow.read ? t.body : t.caption
                    Layout.fillWidth:true; Layout.preferredWidth:1
                }
            }
            Caption {
                objectName:"missingTime"
                Layout.fillWidth:true; wrapMode:Text.Wrap
                visible:!deliveryDialog.group && deliveryRow.arrived
                text:deliveryRow.read ? "没有记录具体的送达和已读时间。" : "没有记录具体的送达时间。"
            }

            ListView {
                id:audience; objectName:"recipientList"
                visible:deliveryDialog.group
                Layout.fillWidth:true; Layout.preferredHeight:Math.min(contentHeight,win.height-(deliveryDialog.message.file ? 254 : 230),444)
                clip:true; boundsBehavior:Flickable.StopAtBounds
                model:deliveryDialog.group ? chat.targetDetails : []
                ScrollBar.vertical:ScrollBar { policy:audience.contentHeight>audience.height+1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff; width:6 }
                delegate:Column {
                    required property int index
                    required property var modelData
                    id:person
                    width:ListView.view.width
                    Label {
                        height:visible ? (win.height<660 ? 26 : 31) : 0
                        visible:person.index===0 || (person.index>0 && person.index<audience.count &&
                            audience.model[person.index-1].rank!==person.modelData.rank)
                        text:["已读","已送达","尚未确认送达","发送失败"][person.modelData.rank] || ""
                        font.pixelSize:t.caption; font.weight:t.bold
                        verticalAlignment:Text.AlignVCenter
                        color:person.modelData.rank===3 ? t.danger : t.accent
                    }
                    RowLayout {
                        width:parent.width-8; height:win.height<660 ? 42 : 47; spacing:11
                        Avatar {
                            t:win.colors; key:"p/"+person.modelData.account
                            glyph:person.modelData.avatar || ""; name:person.modelData.name
                            Layout.preferredWidth:34; Layout.preferredHeight:34
                        }
                        Label {
                            text:person.modelData.name; textFormat:Text.PlainText; color:t.ink
                            Layout.fillWidth:true; elide:Text.ElideRight
                        }
                        Caption { visible:!!text; text:person.modelData.state }
                        Icon {
                            objectName:"retryRecipient"; symbol:"sync"; size:17
                            text:"重试发送给 "+person.modelData.name
                            visible:person.modelData.progress===0 || person.modelData.progress===1
                            onClicked:chat.retryTarget(person.modelData.id)
                        }
                    }
                }
            }
            Caption {
                Layout.fillWidth:true; wrapMode:Text.Wrap
                visible:deliveryDialog.group && !deliveryDialog.message.file
                text:audience.count ? "没有记录具体的送达和已读时间。" : "还没有收件人信息。"
            }
            Caption {
                objectName:"fileReceipt"
                visible:!!deliveryDialog.message.file
                Layout.fillWidth:true; wrapMode:Text.Wrap
                text:deliveryDialog.group ? "没有记录送达和已读时间，也无法确认对方是否已下载。" : "无法确认对方是否已下载。"
            }
        }
    }
    Sheet {
        id: resendGroup; modal:true; anchors.centerIn:parent; width:Math.min(420,win.width-48)
        objectName:"resendGroup"; confirm:true; acceptText:"重新发送"
        title:"重新发给当前群成员？"
        property string message
        property string room
        property string name
        property double version:0
        function ask(id) {
            if (!id || !win.inGroup || !chat.group.canSend) return
            message=id; room=chat.peer; name=chat.title; version=chat.group.epoch
            open()
        }
        ready:win.openSession && win.inGroup && chat.state==="online" && room===chat.peer &&
              !!chat.group.canSend && version>0 && version===chat.group.epoch && !!message
        onAccepted:if (ready && !chat.resend(message,version)) win.inform("消息状态已变化，请重新查看。")
        onClosed:{ message=""; room=""; name=""; version=0 }
        ColumnLayout {
            width:parent.width; spacing:12
            RowLayout {
                Layout.fillWidth:true; spacing:10
                GroupAvatar {
                    t:win.colors; key:"g/"+resendGroup.room; name:resendGroup.name
                    glyph:win.inGroup ? chat.group.avatar || "" : ""
                    faces:win.inGroup ? chat.group.faces || [] : []
                }
                Heading { font.pixelSize:t.body; Layout.fillWidth:true; wrapMode:Text.Wrap; text:resendGroup.name }
            }
            Caption {
                Layout.fillWidth:true; wrapMode:Text.Wrap; lineHeight:1.18
                text:"后来入群的人也可能收到这条新消息。原消息和送达记录会保留。"
            }
            Caption {
                objectName:"groupChanged"; Layout.fillWidth:true
                visible:!resendGroup.ready; color:t.danger; wrapMode:Text.Wrap
                text:"群信息有变化，请关闭后重新核对群成员。"
            }
        }
    }
    Sheet {
        id:rotation; modal:true; anchors.centerIn:parent; width:Math.min(460,win.width-48)
        title:"接受联系人新身份"
        property string account
        onAboutToShow:account=chat.peer
        objectName:"rotation"; confirm:true; destructive:true; acceptText:"接受新身份"
        ready:chat.accounts && chat.state==="online" && chat.peer===account && chat.trust==="changed"
        onAccepted:chat.replaceContact(account)
        Caption { width:parent.width; wrapMode:Text.Wrap
            text:"请先当面或通过其他可信方式确认对方已换设备。接受后，发往旧设备的待发消息将取消。聊天记录会保留，请重新核对安全号码。" }
    }
    Sheet {
        id:historyDialog
        objectName:"historyDialog"; modal:true; width:Math.min(520,win.width-48)
        x:Math.round((win.width-width)/2)
        y:Math.min(132,Math.round((win.height-414)/2))
        title:"搜索聊天记录"
        onAboutToShow:find.text=chat.keyword || ""
        onOpened:find.focusSearch()
        readonly property bool same:chat.accounts && !!chat.keyword && find.text.trim()===chat.keyword
        readonly property bool ready:chat.accounts && !chat.looking && !!find.text.trim() && !find.inputMethodComposing
        ColumnLayout {
            width:parent.width; spacing:12
            RowLayout {
                Layout.fillWidth:true; spacing:9
                Lookup {
                    id:find; objectName:"historyQuery"; Layout.fillWidth:true
                    placeholderText:"搜索消息或文件名"
                    onAccepted:if(historyDialog.ready) chat.searchHistory(text,false)
                }
                Action { text:"搜索"; primary:true; enabled:historyDialog.ready; onClicked:chat.searchHistory(find.text,false) }
            }
            Caption {
                Layout.fillWidth:true; elide:Text.ElideRight
                text:"在「"+(chat.title || "")+"」的本机记录中查找"
                visible:!historyDialog.same
            }
            Caption {
                objectName:"searchNote"; Layout.fillWidth:true; Layout.preferredHeight:60
                verticalAlignment:Text.AlignVCenter; horizontalAlignment:Text.AlignHCenter; wrapMode:Text.Wrap
                font.pixelSize:t.body
                visible:historyDialog.same && (hits.count===0 || chat.looking || chat.searchFailed)
                color:chat.accounts && chat.searchFailed ? t.danger : t.muted
                text:chat.accounts && chat.looking ? "正在搜索…" : chat.accounts && chat.searchFailed ? "无法读取聊天记录，请重试" :
                    chat.accounts && chat.moreMatches ? "这段时间内没有匹配的消息" : "没有匹配的消息，换个关键词试试"
            }
            ListView {
                id:hits; objectName:"searchResults"
                Layout.fillWidth:true; Layout.preferredHeight:Math.min(255,Math.max(75,contentHeight))
                clip:true; boundsBehavior:Flickable.StopAtBounds; reuseItems:true
                visible:count>0 && !chat.looking && !chat.searchFailed
                model:historyDialog.same ? chat.matches : []
                ScrollBar.vertical:ScrollBar { width:5 }
                delegate:Item {
                    id:hit
                    required property var modelData
                    required property int index
                    width:ListView.view.width-9; height:Math.max(64,content.implicitHeight+22)
                    Avatar {
                        x:1; y:10; width:36; height:36; t:win.colors; reactive:false
                        name:hit.modelData.sender || ""; glyph:hit.modelData.avatar || ""
                        key:hit.modelData.author ? "p/"+hit.modelData.author : ""
                    }
                    ColumnLayout {
                        id:content; x:48; y:9; width:parent.width-x; spacing:4
                        RowLayout {
                            Layout.fillWidth:true
                            Heading { objectName:"resultSender"; Layout.fillWidth:true; font.pixelSize:t.body; elide:Text.ElideRight
                                text:hit.modelData.mine ? "我" : hit.modelData.sender || "群成员" }
                            Caption {
                                text:hit.modelData.stamp ? Qt.formatDateTime(new Date(Number(hit.modelData.stamp)),
                                    new Date(Number(hit.modelData.stamp)).getFullYear()===new Date().getFullYear() ? "MM-dd hh:mm" : "yyyy-MM-dd hh:mm") : hit.modelData.time || ""
                            }
                        }
                        RowLayout {
                            Layout.fillWidth:true; spacing:5
                            Glyph { visible:!!hit.modelData.file; Layout.preferredWidth:18; Layout.preferredHeight:18; symbol:"file"; tint:t.accent }
                            TextEdit {
                                objectName:"resultText"; Layout.fillWidth:true; readOnly:true; selectByMouse:true
                                wrapMode:TextEdit.Wrap; textFormat:TextEdit.PlainText; color:t.ink
                                font.family:t.family; font.pixelSize:t.body
                                selectionColor:t.accent; selectedTextColor:t.solidText
                                text:hit.modelData.body
                            }
                        }
                    }
                    Rectangle { visible:hit.index>0; x:48; width:parent.width-x; height:1; color:t.line }
                }
            }
            Action { text:"继续搜索更早的记录"; visible:historyDialog.same && chat.moreMatches
                Layout.alignment:Qt.AlignHCenter; enabled:historyDialog.ready
                onClicked:chat.searchHistory(find.text,true) }
        }
    }
    Sheet {
        id:clearDialog; modal:true; anchors.centerIn:parent; width:Math.min(440,win.width-48)
        objectName:"clearChat"; title:"清空本机记录"
        property string key
        property string name
        function ask(id,label) { key=id || ""; name=label || chat.title; open() }
        confirm:true; destructive:true; acceptText:"清空"
        onAccepted:if(win.openSession && chat.state==="online") {
            if (key) chat.clearConversation(key)
            else chat.clearHistory()
        }
        Caption { width:parent.width; wrapMode:Text.Wrap
            text:"删除此设备上「"+clearDialog.name+"」的聊天记录。待发送的消息和聊天加密设置会保留。" }
    }
    Sheet {
        id:details; objectName:"contactDetails"; side:true; modal:true
        x:win.width-width*reveal; y:0; height:win.height; width:Math.min(362,win.width-50)
        title:"联系人资料"
        property var person: ({})
        onAboutToShow:person=chat.contact
        contentItem:ScrollView {
            clip:true; contentWidth:availableWidth
            ColumnLayout {
                width:parent.width; spacing:7
                Avatar {
                    t:win.colors; Layout.alignment:Qt.AlignHCenter; Layout.preferredWidth:76; Layout.preferredHeight:76
                    key:details.person.account ? "p/"+details.person.account : ""
                    name:details.person.name || ""; glyph:details.person.avatar || ""
                    online:chat.accounts && !!chat.contact.online
                }
                Heading { Layout.fillWidth:true; horizontalAlignment:Text.AlignHCenter; elide:Text.ElideRight; text:details.person.name || "" }
                Caption { Layout.alignment:Qt.AlignHCenter; text:details.person.username ? "@"+details.person.username : "" }
                Caption { Layout.fillWidth:true; horizontalAlignment:Text.AlignHCenter; visible:!!text; wrapMode:Text.Wrap; text:details.person.bio || "" }
                PhotoTools { account:details.person.account ? "p/"+details.person.account : "" }
                PhotoError {}
                Rectangle { Layout.fillWidth:true; implicitHeight:1; color:t.line }
                RowLayout {
                    Layout.fillWidth:true
                    Glyph { symbol:"shield-check"; tint:chat.trust==="verified" ? t.accent : t.warning }
                    ColumnLayout {
                        spacing:3
                        Label { text:chat.trust==="verified" ? "身份已核验" : chat.trust==="changed" ? "设备身份已变化" : "身份未核验"
                            color:chat.trust==="verified" ? t.accent : t.warning; font.weight:t.bold }
                            Caption {
                                text:chat.secure && chat.trust==="changed" ? "已暂停发送" :
                                    chat.secure && chat.encrypted ? "已启用端到端加密" : "发送消息时自动加密"
                            }
                    }
                    Item { Layout.fillWidth:true }
                    Icon {
                        symbol:"ellipsis"; text:"管理联系人"; objectName:"personTools"; onClicked:personMenu.near(this)
                        PopupList {
                            id:personMenu; objectName:"personActions"
                            Choice { symbol:"minus"; danger:true; text:"移除好友"; onTriggered:relation.ask("remove") }
                            Choice { symbol:"invalid"; danger:true; text:"加入黑名单"; onTriggered:relation.ask("block") }
                            Choice { symbol:"trash"; danger:true; text:"清空本机记录"; separate:true
                                onTriggered:{ details.close(); clearDialog.ask() } }
                        }
                    }
                }
                Command { visible:chat.accounts && !!chat.number; text:"安全号码与二维码"; objectName:"viewNumber"; symbol:"lock-keyhole"; onClicked:{details.close();safety.open()} }
                Command { visible:win.page==="contacts"; text:"发消息"; symbol:"message-circle"; onClicked:{details.close();win.talk(chat.peer)} }
                Command { text:"搜索聊天记录"; symbol:"search"; onClicked:{details.close();historyDialog.open()} }
                Command { text:chat.accounts && chat.contact.pinned ? "取消置顶" : "置顶聊天"
                    symbol:chat.accounts && chat.contact.pinned ? "unpin" : "pin"; onClicked:chat.settings(!chat.contact.pinned,chat.contact.muted) }
                Command { text:chat.accounts && chat.contact.muted ? "取消静音" : "消息静音"
                    symbol:chat.accounts && chat.contact.muted ? "bell" : "bell-off"; onClicked:chat.settings(chat.contact.pinned,!chat.contact.muted) }
            }
        }
    }
    Sheet {
        id:profileDialog; modal:true; anchors.centerIn:parent; width:Math.min(440,win.width-48)
        title:"个人资料"
        confirm:true; acceptText:"保存"
        onAboutToShow:{
            win.photoError=""
            display.text=chat.profile.name || ""
            glyph.text=chat.profile.avatar || ""
            bio.text=chat.profile.bio || ""
        }
        ready:!!display.text.trim() && !profileIssue.text
        onAccepted:chat.edit(display.text,glyph.text,bio.text)
        objectName:"profileDialog"
        ColumnLayout {
            width:parent.width; spacing:10
            RowLayout {
                spacing:16; Layout.fillWidth:true
                Avatar { t:win.colors; Layout.preferredWidth:62; Layout.preferredHeight:62
                    key:chat.accounts && chat.profile.account ? "p/"+chat.profile.account : ""; name:display.text; glyph:glyph.text }
                ColumnLayout {
                    Layout.fillWidth:true; spacing:0
                    Caption { leftPadding:14; text:chat.accounts && chat.profile.username ? "@"+chat.profile.username : "" }
                    PhotoTools { Layout.alignment:Qt.AlignLeft; account:chat.accounts && chat.profile.account ? "p/"+chat.profile.account : "" }
                }
            }
            PhotoError {}
            GridLayout {
                Layout.fillWidth:true; columns:2; rowSpacing:10; columnSpacing:14
                Caption { text:"昵称" }
                Field { id:display; objectName:"displayName"; Layout.fillWidth:true; placeholderText:"你的昵称"; maximumLength:24
                    Accessible.name:"昵称"; onAccepted:glyph.forceActiveFocus() }
                Caption { text:"头像符号" }
                Field { id:glyph; objectName:"avatarSymbol"; Layout.fillWidth:true; placeholderText:"可选，好友也能看到"; maximumLength:6
                    Accessible.name:"头像符号"; onAccepted:bio.forceActiveFocus() }
                Caption { text:"个人简介" }
                Field { id:bio; objectName:"about"; Layout.fillWidth:true; placeholderText:"简单介绍自己"; maximumLength:192
                    Accessible.name:"个人简介"; onAccepted:if (profileDialog.ready) profileDialog.accept() }
            }
            Caption {
                id:profileIssue; objectName:"profileIssue"; visible:!!text
                Layout.fillWidth:true; color:t.danger; wrapMode:Text.Wrap
                text:profileDialog.visible && chat.accounts ? chat.profileIssue(display.text,glyph.text,bio.text) : ""
            }
        }
    }
    Sheet {
        id: passwordDialog; modal:true; anchors.centerIn:parent; width:Math.min(420,win.width-48)
        title:"修改密码"; objectName:"passwordDialog"
        confirm:true; acceptText:"保存"
        ready:!!oldPassword.text && !!newPassword.text && newPassword.text===again.text
        onOpened:oldPassword.forceActiveFocus()
        onClosed:{ oldPassword.clear(); newPassword.clear(); again.clear() }
        onAccepted:chat.changePassword(oldPassword.text,newPassword.text)
        ColumnLayout {
            width:parent.width; spacing:10
            Field { id:oldPassword; Layout.fillWidth:true; echoMode:TextInput.Password; placeholderText:"当前密码"
                Accessible.name:"当前密码"; onAccepted:newPassword.forceActiveFocus() }
            Field { id:newPassword; Layout.fillWidth:true; echoMode:TextInput.Password; placeholderText:"新密码，建议至少 12 个字符"
                Accessible.name:"新密码"; onAccepted:again.forceActiveFocus() }
            Field { id:again; Layout.fillWidth:true; echoMode:TextInput.Password; placeholderText:"再次输入新密码"
                Accessible.name:"确认新密码"; onAccepted:if (passwordDialog.ready) passwordDialog.accept() }
            Caption { visible:!!again.text && again.text!==newPassword.text; color:t.danger; text:"两次输入的新密码不一致" }
        }
    }
    Sheet {
        id:lockForm; anchors.centerIn:parent; modal:true; width:Math.min(440,win.width-48)
        objectName:"lockForm"; title:"本机应用锁"
        readonly property bool active:!!win.gate && win.gate.enabled
        readonly property bool replacing:!active || replace.checked
        readonly property bool valid:(!active || !!previous.text) &&
            (!replacing || (secret.text.length>=8 && secret.text===repeat.text))
        property bool attempted:false
        function save() {
            if (!valid || !win.online || !win.gate) return
            attempted=true
            if (win.gate.configure(previous.text,replacing ? secret.text : previous.text,
                                   [0,1,5,15,30][duration.currentIndex],false)) close()
        }
        onAboutToShow:{
            attempted=false
            replace.checked=false
            duration.currentIndex=[0,1,5,15,30].indexOf(win.gate.minutes)
        }
        onClosed:{ previous.clear(); secret.clear(); repeat.clear(); disableLock.close() }
        ColumnLayout {
            width:parent.width; spacing:10
            Caption { Layout.fillWidth:true; wrapMode:Text.Wrap
                text:"锁定会中断文件传输并退出登录。应用锁口令独立于登录密码，忘记后无法在本机找回。" }
            Field { id:previous; objectName:"oldSecret"; visible:lockForm.active; Layout.fillWidth:true
                echoMode:TextInput.Password; placeholderText:"当前应用锁口令"; Accessible.name:placeholderText }
            Check { id:replace; objectName:"replaceSecret"; visible:lockForm.active; text:"更换应用锁口令" }
            Field { id:secret; objectName:"newSecret"; visible:lockForm.replacing; Layout.fillWidth:true
                echoMode:TextInput.Password; placeholderText:"新应用锁口令，至少 8 个字符"; Accessible.name:placeholderText
                onAccepted:repeat.forceActiveFocus() }
            Field { id:repeat; objectName:"repeatSecret"; visible:lockForm.replacing; Layout.fillWidth:true
                echoMode:TextInput.Password; placeholderText:"再次输入新口令"; Accessible.name:placeholderText; onAccepted:lockForm.save() }
            RowLayout {
                Layout.fillWidth:true
                Caption { text:"自动锁定"; Layout.fillWidth:true }
                Selector { t:win.colors; objectName:"lockDuration"; Accessible.name:"自动锁定"; id:duration
                    model:["仅手动锁定","空闲 1 分钟","空闲 5 分钟","空闲 15 分钟","空闲 30 分钟"] }
            }
            Caption {
                objectName:"lockIssue"; color:t.danger; Layout.fillWidth:true; wrapMode:Text.Wrap; visible:!!text
                text:lockForm.replacing && !!repeat.text && repeat.text!==secret.text ? "两次输入不一致" :
                    lockForm.attempted && win.gate ? win.gate.warning : ""
            }
            RowLayout {
                Layout.fillWidth:true; spacing:8; Layout.topMargin:8
                Action { text:"关闭应用锁"; danger:true; objectName:"disableLock"; enabled:!!previous.text
                    visible:lockForm.active; onClicked:disableLock.open() }
                Item { Layout.fillWidth:true }
                Action { text:"取消"; quiet:true; onClicked:lockForm.close() }
                Action { text:"保存"; objectName:"saveLock"; primary:true; enabled:lockForm.valid; onClicked:lockForm.save() }
            }
        }
    }
    Sheet {
        id:disableLock; objectName:"confirmUnlock"; modal:true; anchors.centerIn:parent; width:380
        title:"关闭应用锁？"; confirm:true; destructive:true; acceptText:"确认关闭"
        contentItem:Caption { wrapMode:Text.Wrap; text:"关闭后，这台电脑上的聊天不再需要应用锁口令才能查看。" }
        onAccepted:{
            lockForm.attempted=true
            if (win.online && lockForm.visible && win.gate && win.gate.configure(previous.text,"",0,true)) lockForm.close()
        }
    }
    Native.FileDialog {
        id:scanFile
        title:"导入通过其他可信方式取得的二维码"
        nameFilters:["图片 (*.png *.jpg *.jpeg)"]
        onAccepted:if (win.online && safety.visible) chat.compare(safety.account,safety.digits,selectedFile,channel.checked && safety.visible)
    }
    Connections {
        target:chat
        ignoreUnknownSignals:true
        function onCodeReady(account,digits,image) {
            if (account===safety.account && digits===safety.digits) safety.picture=image
        }
        function onCompared(account,digits,matched) {
            if (account===safety.account && digits===safety.digits)
                safety.report=matched ? "核验成功，已确认对方的设备。" : "核验失败，请重新确认联系人和图片来源。"
        }
    }
    Sheet {
        id:safety; objectName:"safetyDialog"; modal:true; anchors.centerIn:parent; width:Math.min(440,win.width-48)
        property string digits: ""
        property bool forFile:false
        onClosed:{ forFile=false; picture=""; digits=""; account=""; report="" }
        property string account: ""
        property string picture:""
        property string report:""
        readonly property bool current:!!digits && chat.number===digits && chat.peer===account && chat.state==="online"
        property string label
        property string handle
        property string face
        onAboutToShow: {
            digits=chat.number; account=chat.peer; picture=""; report=""; channel.checked=false
            label=chat.title || "联系人"
            face=chat.accounts ? chat.contact.avatar || "" : ""
            safety.handle=chat.accounts && chat.contact.username ? "@"+chat.contact.username : ""
            if (current) chat.fingerprint(account,digits)
        }
        title:forFile ? "发送文件前核验身份" : "核验联系人身份"
        ColumnLayout {
            width:parent.width; spacing:10
            RowLayout {
                Layout.fillWidth:true; spacing:10
                Avatar {
                    t:win.colors; key:"p/"+safety.account
                    name:safety.label; glyph:safety.face
                    Layout.preferredWidth:40; Layout.preferredHeight:40
                }
                ColumnLayout {
                    Layout.fillWidth:true; spacing:0
                    Heading { font.pixelSize:16; text:safety.label; Layout.fillWidth:true; elide:Text.ElideRight }
                    Caption { visible:!!text; text:safety.handle; Layout.fillWidth:true; elide:Text.ElideRight }
                }
            }
            Image {
                visible:safety.current && !!safety.picture
                Layout.alignment:Qt.AlignHCenter
                Layout.preferredWidth:Math.max(108,Math.min(204,win.height-414))
                Layout.preferredHeight:Layout.preferredWidth
                source:safety.current ? safety.picture : ""; cache:false; smooth:false
            }
            Label {
                Layout.fillWidth:true; horizontalAlignment:Text.AlignHCenter
                textFormat:Text.PlainText; font.family:"Consolas"; font.pixelSize:20; color:t.ink
                text:safety.current ? safety.digits.match(/.{20}/g).map(line=>line.match(/.{5}/g).join("  ")).join("\n") : ""
            }
            Caption {
                Layout.fillWidth:true; wrapMode:Text.Wrap
                text:"请当面逐组核对号码，或导入通过其他可信方式取得的二维码。"
            }
            RowLayout {
                Layout.fillWidth:true
                Check { id:channel; Layout.fillWidth:true; text:"图片来自其他可信渠道" }
                Action { text:"导入二维码"; enabled:channel.checked && safety.current; onClicked:scanFile.open() }
            }
            Caption {
                Layout.fillWidth:true; wrapMode:Text.Wrap
                color:safety.current && safety.report.startsWith("核验成功") ? t.accent : t.danger
                visible:!safety.current || !!safety.report
                text:safety.current ? safety.report : "身份或连接已变化，请重新核验。"
            }
            Action {
                Layout.fillWidth:true; primary:true; objectName:"verifyNumber"
                text:safety.report.startsWith("核验成功") && safety.current ? "完成" : "我已逐组核对，号码一致"
                enabled:chat.secure && safety.current
                onClicked:{
                    if (!safety.report.startsWith("核验成功")) chat.verify(safety.digits)
                    safety.close()
                }
            }
        }
    }
    Rectangle {
        x:pages.x; y:pages.y; width:pages.width; height:pages.height
        color:pages.currentIndex===1 ? t.paper : t.canvas
        clip:true
        Image {
            anchors.left:parent.left; anchors.top:parent.top
            width:parent.width*2; height:parent.height*2
            transformOrigin:Item.TopLeft; scale:0.5
            fillMode:Image.Tile
            smooth:true
            cache:true
            objectName:"backdrop"
            asynchronous:true; retainWhileLoading:true
            opacity:t.dark ? 0.067 : 0.092
            source:pages.currentIndex===1 && t.art && prefs.paper ? t.art.wallpaper(prefs.paper,t.dark) : ""
        }
    }
    RowLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            visible: chat.state==="online"
            color: t.rail
            Layout.fillHeight: true
            Layout.preferredWidth: win.railWidth
            component Destination: Icon {
                property string page
                objectName:"nav-"+page
                Layout.alignment: Qt.AlignHCenter
                implicitWidth: win.compact ? 38 : 42
                rail: true
                size: 22
                checked: win.page===page
                onClicked: win.page=page
            }
            ColumnLayout {
                anchors.fill:parent
                spacing:8
                Brand {
                    t:win.colors
                    Layout.alignment:Qt.AlignHCenter
                    Layout.topMargin:16
                    Layout.bottomMargin:18
                    Layout.preferredWidth:36
                    Layout.preferredHeight:36
                }
                Destination { page:"chat"; symbol:"message-circle"; text:"聊天" }
                Destination {
                    page:"contacts"; symbol:"users"; text:win.pending ? "好友 · "+win.pending+" 条新申请" : "好友"
                    visible:chat.accounts
                    Rectangle {
                        visible:win.pending>0; objectName:"requestBadge"
                        anchors.right:parent.right; anchors.top:parent.top; anchors.margins:2
                        width:10; height:10; radius:5; color:t.mint; border.color:t.rail; border.width:1
                    }
                }
                Item { Layout.fillHeight:true }
                Icon {
                    Layout.alignment: Qt.AlignHCenter
                    implicitWidth: win.compact ? 38 : 42
                    visible: !!win.gate && win.gate.enabled
                    rail: true
                    symbol: "lock-keyhole"; text: "立即锁定  Ctrl+L"
                    onClicked:win.gate.lock()
                }
                Destination { page:"settings"; symbol:"settings"; text:"设置"; Layout.bottomMargin:chat.accounts ? 4 : 16 }
                AbstractButton {
                    Layout.alignment:Qt.AlignHCenter; Layout.bottomMargin:16
                    visible:chat.accounts && !!chat.profile.account
                    implicitWidth:38; implicitHeight:38; Accessible.name:"个人资料"
                    contentItem:Avatar { t:win.colors; name:chat.accounts ? chat.profile.name || "" : ""
                        glyph:chat.accounts ? chat.profile.avatar || "" : ""
                        key:chat.accounts && chat.profile.account ? "p/"+chat.profile.account : "" }
                    background:Rectangle { radius:19; border.color:t.mint; border.width:parent.visualFocus?2:0; color:"transparent" }
                    padding:2
                    onClicked:profileDialog.open()
                }
            }
        }
        Rectangle {
            visible: win.page === "chat" && chat.state === "online"
            color:t.panel
            Layout.fillHeight:true
            Layout.preferredWidth:win.rosterWidth
            Rectangle { width:1; color:t.line; anchors { top:parent.top; bottom:parent.bottom; right:parent.right } }
            ColumnLayout {
                anchors.fill:parent
                anchors.rightMargin:1
                spacing:0
                RowLayout {
                    Layout.leftMargin:18; Layout.rightMargin:12; Layout.preferredHeight:t.bar; Layout.fillWidth:true
                    Heading { text:"聊天"; Layout.fillWidth:true; font.pixelSize:22 }
                    Icon { symbol:"square-pen"; visible:chat.accounts && chat.groupsReady; text:"新建群聊"; objectName:"newGroup"; onClicked:{ groupForm.mode="create"; groupForm.open() } }
                }
                Lookup {
                    id:searchBox; objectName:"filter"; results:inbox; hint:globalSearch.nativeText
                    visible:chat.accounts
                    Layout.fillWidth:true
                    Layout.leftMargin:12; Layout.rightMargin:12; Layout.bottomMargin:10
                    implicitHeight:36; font.pixelSize:t.caption
                    placeholderText:"搜索联系人和群聊"
                    onReset:chat.filter("")
                    onTextEdited:{ chat.filter(text); first() }
                    onChosen:row=>openChat(chat.filtered(text,row))
                    function openChat(entry) {
                        if (!entry || (!entry.room && !entry.account && !entry.name)) return
                        if (!entry.selected) {
                            if (entry.group) chat.selectGroup(entry.room)
                            else chat.select(entry.account || entry.name)
                        }
                        if (text) { clear(); chat.filter("") }
                        body.forceActiveFocus()
                    }
                }
                ListView {
                    id:inbox; objectName:"chats"; reuseItems:true
                    Layout.fillWidth:true; Layout.fillHeight:true; clip:true; spacing:0
                    boundsBehavior:Flickable.StopAtBounds
                    Caption { visible:inbox.count===0; anchors.horizontalCenter:parent.horizontalCenter; y:42
                        text:searchBox.text ? "没有匹配的聊天" : "暂无聊天" }
                    model:chat.accounts ? chat.conversations : chat.people
                    delegate: ItemDelegate {
                        id:tile; objectName:"conversationRow"
                        property bool pooled:false
                        ListView.onPooled:{ pooled=true; options.close() }
                        ListView.onReused:pooled=false
                        readonly property bool manageable:chat.accounts && (!entry.group || !!entry.joined)
                        function showMenu() { if (!pooled) options.near(tile) }
                        Keys.onMenuPressed:showMenu()
                        Keys.onPressed:event=>{if(event.key===Qt.Key_F10 && event.modifiers & Qt.ShiftModifier){options.near(tile);event.accepted=true}}
                        ContextMenu.menu:PopupList {
                            id:options
                            objectName:"conversationMenu"
                            Choice { symbol:"message-circle"; text:"打开聊天"; onTriggered:tile.clicked() }
                            Choice { symbol:"user-round"; visible:chat.accounts; text:entry.group?"群资料":"联系人资料"; onTriggered:{ tile.clicked(); Qt.callLater(win.showInfo) } }
                                Choice { symbol:entry.pinned ? "unpin" : "pin"; visible:tile.manageable; text:entry.pinned?"取消置顶":"置顶聊天"; onTriggered:chat.configure(entry.key,!entry.pinned,!!entry.muted) }
                                Choice { symbol:entry.muted ? "bell" : "bell-off"; visible:tile.manageable; text:entry.muted?"取消静音":"消息静音"; onTriggered:chat.configure(entry.key,!!entry.pinned,!entry.muted) }
                                Choice { objectName:"markLocal"; symbol:"ticks"; visible:tile.manageable && entry.unread>0; text:"标记已读"; onTriggered:chat.markRead(entry.key) }
                                Choice { objectName:"clearLocal"; symbol:"trash"; separate:true; danger:true; visible:tile.manageable; text:"清空本机记录"; onTriggered:clearDialog.ask(entry.key,entry.name) }
                        }
                        required property var entry
                        readonly property bool selected:chat.accounts ? !!entry.selected : chat.peer===entry.name
                        readonly property bool candidate:options.visible || (searchBox.choosing && ListView.isCurrentItem)
                        readonly property bool reveal:hovered || visualFocus || more.activeFocus
                        readonly property bool draft:win.draftRevision>=0 && !tile.selected && win.drafts.has(entry.key)
                        readonly property int diameter:win.compact ? 40 : t.face
                        width:ListView.view.width
                        height:win.compact ? 62 : t.row
                        leftPadding:win.compact ? 10 : 14
                        rightPadding:win.compact ? 10 : 14
                        verticalPadding:6
                        Accessible.name:entry.name+(entry.unread>0 ? "，"+entry.unread+" 条未读" : "")
                        background:Rectangle {
                            id:surface
                            property real active:tile.selected ? 1 : 0
                            property real hover:tile.candidate || tile.hovered || tile.visualFocus || tile.down ? 1 : 0
                            readonly property color fill:Qt.tint(t.panel,Qt.alpha(tile.down ? t.pressed : t.over,hover))
                            color:Qt.tint(fill,Qt.alpha(t.wash,active))
                            border.color:tile.candidate || tile.visualFocus ? t.accent : "transparent"
                            Behavior on active { enabled:tile.selected && !tile.pooled; NumberAnimation { duration:t.select; easing.type:t.curve } }
                            Behavior on hover { enabled:!tile.pooled; NumberAnimation { duration:t.hover; easing.type:t.curve } }
                            Rectangle { width:3; height:32; radius:1; anchors.verticalCenter:parent.verticalCenter; color:t.accent; visible:tile.selected; opacity:0.65+0.35*surface.active }
                        }
                        contentItem: RowLayout {
                            spacing:win.compact ? 9 : 12
                            Loader {
                                Layout.preferredWidth:tile.diameter; Layout.preferredHeight:tile.diameter
                                sourceComponent:entry.group ? groupFace : privateFace
                                Component { id:groupFace
                                    GroupAvatar { t:win.colors; faces:entry.faces || []; key:entry.key || ""; name:entry.name; glyph:entry.avatar || ""; rim:surface.color }
                                }
                                Component { id:privateFace
                                    Avatar { t:win.colors; key:entry.key || entry.name; online:!!entry.online; name:entry.name; glyph:entry.avatar || ""; rim:surface.color }
                                }
                            }
                            ColumnLayout {
                                Layout.fillWidth:true; spacing:4
                                RowLayout {
                                    Layout.fillWidth:true; spacing:4
                                    Label {
                                        text:entry.name; font.pixelSize:win.compact ? t.body : t.message; font.weight:t.bold
                                        color:t.ink; Layout.fillWidth:true; elide:Text.ElideRight; textFormat:Text.PlainText
                                    }
                                    MessageStatus {
                                        visible:!!entry.mark && !tile.draft && !entry.invited
                                        Layout.preferredWidth:17; Layout.preferredHeight:17
                                        t:win.colors; mark:entry.mark || ""; group:!!entry.group
                                        animate:false
                                    }
                                    Caption {
                                        color:entry.unread>0 && !entry.muted ? t.accent : t.muted
                                        text:entry.last ? Qt.formatDateTime(new Date(Number(entry.last)),
                                            new Date(Number(entry.last)).toDateString()===new Date().toDateString()?"hh:mm":"MM-dd") : ""
                                        font.pixelSize:win.compact ? 11 : t.small
                                    }
                                }
                                RowLayout {
                                    Layout.fillWidth:true; spacing:4
                                    Item {
                                        Layout.fillWidth:true; implicitHeight:excerpt.implicitHeight
                                        Caption {
                                            id:byline; objectName:"previewName"
                                            text:!tile.draft && !entry.invited && entry.group && entry.preview ? entry.author || "" : ""
                                            visible:!!text; color:t.accent; font.pixelSize:t.caption
                                            readonly property bool fits:implicitWidth+66<=parent.width && implicitWidth<=parent.width/2
                                            width:!visible ? 0 : fits ? Math.ceil(implicitWidth) : Math.min(implicitWidth,Math.floor(parent.width*0.38))
                                            elide:Text.ElideRight; maximumLineCount:1
                                        }
                                        Caption {
                                            id:excerpt; objectName:"previewText"
                                            x:byline.width; width:Math.max(0,parent.width-x)
                                            elide:Text.ElideRight; maximumLineCount:1
                                            font.pixelSize:t.caption; color:tile.draft ? t.accent : t.muted
                                            text:tile.draft ? "草稿" : entry.invited ? "入群邀请" : entry.preview ?
                                                (byline.text ? "：" : "")+entry.preview :
                                                entry.group ? (entry.joined ? (entry.members||[]).length+" 位成员" : "历史群聊") :
                                                entry.online ? "在线" : "离线"
                                        }
                                    }
                                    Glyph { visible:!!entry.muted && !tile.reveal; symbol:"bell-off"; tint:t.muted; Layout.preferredWidth:14; Layout.preferredHeight:14 }
                                    Glyph { visible:!!entry.pinned && !tile.reveal; symbol:"pin"; tint:t.muted; Layout.preferredWidth:14; Layout.preferredHeight:14 }
                                    Item {
                                        visible:tile.reveal
                                        implicitWidth:21; implicitHeight:18
                                        Icon {
                                            id:more; anchors.centerIn:parent; implicitWidth:24
                                            symbol:"ellipsis"; text:"聊天操作"; size:17
                                            onClicked:options.near(more)
                                        }
                                    }
                                    Rectangle {
                                        visible:entry.unread>0; implicitWidth:Math.max(20,badge.implicitWidth+10); implicitHeight:20
                                        radius:10; color:entry.muted ? t.muted : t.solid
                                        Label { id:badge; anchors.centerIn:parent; text:entry.unread>99 ? "99+" : entry.unread || 0
                                            color:entry.muted ? t.panel : t.solidText; font.pixelSize:11; font.weight:Font.DemiBold }
                                    }
                                }
                            }
                        }
                        onClicked:searchBox.openChat(entry)
                    }
                }
            }
        }
        StackLayout {
            id:pages
            Layout.margins:0
            onCurrentIndexChanged:fade.restart()
            NumberAnimation { id:fade; target:pages; property:"opacity"; from:0.85; to:1; duration:t.appear; easing.type:t.curve }
            Layout.fillHeight:true; Layout.fillWidth:true
            currentIndex: chat.state!=="online" ? 0 : win.page==="settings" ? 2 : win.page==="contacts" ? 3 : 1
            Rectangle {
                color:t.panel
                readonly property bool connected:chat.state==="online"
                id:access
                function focusField() {
                    if (!visible || connection.visible || chat.state!=="offline") return
                    if (welcome) join.forceActiveFocus()
                    else if (nick.visible) nick.forceActiveFocus()
                    else if (user.text) password.forceActiveFocus()
                    else user.forceActiveFocus()
                }
                readonly property bool ready:visible && chat.state==="offline"
                onReadyChanged:if (ready) Qt.callLater(focusField)
                Component.onCompleted:Qt.callLater(focusField)
                readonly property bool welcome:chat.accounts && !win.certificate && !connected
                readonly property bool reconnecting:chat.state==="connecting" && chat.notice==="reconnecting"
                Landscape {
                    id:scenery; t:win.colors
                    height:parent.height
                    visible:!access.connected
                    width:visible ? Math.round(parent.width*0.417) : 0
                }
                ColumnLayout {
                    anchors.centerIn:signIn
                    visible:access.reconnecting
                    spacing:12
                    Glyph {
                        Layout.alignment:Qt.AlignHCenter; Layout.preferredWidth:30; Layout.preferredHeight:30
                        id:syncing; objectName:"reconnectIcon"; symbol:"sync"; tint:t.accent
                        RotationAnimation on rotation {
                            from:0; to:360; duration:1700; loops:Animation.Infinite
                            onStopped:syncing.rotation=0
                            running:access.reconnecting && !t.reduced && win.visible && win.openSession
                        }
                    }
                    Heading { text:"正在重新连接…"; Layout.alignment:Qt.AlignHCenter }
                    Caption { text:"网络中断，连接恢复后将自动返回。"; Layout.alignment:Qt.AlignHCenter }
                    Action { text:"取消连接"; objectName:"stopReconnect"; quiet:true
                        onClicked:chat.logout(); Layout.alignment:Qt.AlignHCenter }
                }
                ScrollView {
                    id:signIn
                    visible:!access.reconnecting
                    anchors.left:scenery.right; anchors.right:parent.right
                    height:parent.height; contentWidth:availableWidth; clip:true
                    contentHeight:Math.max(height,form.implicitHeight+48)
                    ColumnLayout {
                        id:form
                        width:Math.min(352,signIn.availableWidth-60)
                        x:Math.round((signIn.availableWidth-width)/2)
                        y:Math.max(24,Math.floor((signIn.height-implicitHeight)/2))
                        spacing:9
                        Heading {
                            text:access.welcome ? "欢迎使用 CipherChat" : win.recovering ? "更换登录设备" : win.signup ? "创建账号" : "欢迎回来"
                            font.pixelSize:26; Layout.bottomMargin:12
                        }
                        RowLayout {
                            visible:chat.state==="connecting"
                            Rectangle { width:9; height:9; radius:5; color:t.warning }
                            Label { color:t.ink; text:"正在连接…" }
                        }
                        Label { visible:nick.visible; text:chat.accounts ? "显示昵称" : "临时昵称"; color:t.ink }
                        Field {
                            id:nick; objectName:"nickname"; visible:!access.welcome && !access.connected && (!chat.accounts || win.signup)
                            Layout.fillWidth:true; placeholderText:"输入昵称"; maximumLength:24; enabled:host.enabled
                            onAccepted:if(chat.accounts) user.forceActiveFocus(); else join.clicked()
                        }
                        Label { visible:user.visible; text:"用户名"; color:t.ink; Layout.topMargin:nick.visible ? 4 : 0 }
                        Field {
                            id:user; objectName:"username"; text:prefsNet.username
                            visible:chat.accounts && !access.connected && !access.welcome; Layout.fillWidth:true
                            Accessible.name:"用户名"; placeholderText:win.signup ? "3–24 位英文字母、数字或下划线" : ""
                            enabled:host.enabled; onAccepted:password.forceActiveFocus()
                        }
                        RowLayout {
                            visible:password.visible; Layout.fillWidth:true; Layout.topMargin:4
                            Label { text:"密码"; color:t.ink; Layout.fillWidth:true }
                            Action {
                                objectName:"recoverDevice"; text:"更换设备"; quiet:true
                                visible:host.enabled && !win.signup && !win.recovering
                                horizontalPadding:0; verticalPadding:0; Layout.preferredHeight:23
                                font.pixelSize:t.caption
                                onClicked:{
                                    win.recovering=true; win.page="login"
                                    password.clear(); recovery.clear(); access.focusField()
                                }
                            }
                        }
                        Field {
                            id:password; objectName:"password"; placeholderText:win.signup ? "建议至少使用 12 个字符" : ""; visible:chat.accounts && !access.connected && !access.welcome
                            Layout.fillWidth:true; echoMode:TextInput.Password; Accessible.name:"密码"
                            enabled:host.enabled; onAccepted:if(win.recovering) recovery.forceActiveFocus(); else if(join.enabled) join.clicked()
                        }
                        Caption { visible:win.recovering && !access.connected && !access.welcome; Layout.fillWidth:true; wrapMode:Text.Wrap
                            text:"请向管理员申请 32 位一次性恢复码。" }
                        Field { id:recovery; objectName:"recoveryCode"; visible:win.recovering && !access.connected && !access.welcome; Layout.fillWidth:true
                            echoMode:TextInput.Password; enabled:host.enabled; placeholderText:"一次性恢复码"; onAccepted:if(join.enabled) join.clicked() }
                        RowLayout {
                            visible:!!prompt.text; Layout.fillWidth:true; spacing:7
                            Glyph {
                                symbol:"alert"; tint:t.danger; Layout.preferredWidth:17; Layout.preferredHeight:17
                                Layout.alignment:Qt.AlignTop; Layout.topMargin:1
                            }
                            Label {
                                id:prompt; objectName:"loginNotice"
                                text:chat.secure ? chat.problem : chat.notice ? "连接未完成，请检查设置。" : ""
                                Layout.fillWidth:true; wrapMode:Text.Wrap; textFormat:Text.PlainText
                                color:t.danger; font.pixelSize:t.caption; lineHeight:1.2
                            }
                        }
                        Caption {
                            visible:access.welcome && host.enabled && !chat.problem
                            Layout.fillWidth:true; wrapMode:Text.Wrap
                            font.pixelSize:t.body; lineHeight:1.35
                            text:"请向管理员获取服务器地址和证书文件。完成连接设置后，就可以注册或登录了。"
                        }
                        Action {
                            id:join; objectName:"join"; primary:true; Layout.fillWidth:true; Layout.preferredHeight:42; Layout.topMargin:8
                            text:chat.state==="connecting" ? "取消连接" :
                                 access.welcome ? "设置连接" :
                                 win.recovering ? "下一步" : win.signup ? "注册并登录" : "登录"
                            enabled:!host.enabled || access.welcome || !chat.accounts || (win.recovering ? handoff.ready :
                                !!user.text.trim() && !!password.text && (!win.signup || !!nick.text.trim()))
                            onClicked: {
                                if (chat.state !== "offline") { chat.logout(); return }
                                if (!win.certificate) { win.advanced(); return }
                                win.page="login"
                                if (chat.accounts) {
                                    if (win.recovering) { if (handoff.ready) handoff.open(); return }
                                    chat.loginAccount(prefsNet.address,prefsNet.number,win.certificate,nick.text,user.text,password.text,win.signup)
                                    password.clear(); recovery.clear()
                                } else chat.login(prefsNet.address,prefsNet.number,win.certificate,nick.text)
                            }
                        }
                        RowLayout { Layout.fillWidth:true
                        Action { objectName:"toggleAccount"; quiet:true; horizontalPadding:0; visible:chat.accounts && host.enabled && !access.welcome && !win.recovering; text:win.signup ? "已有账号，返回登录" : "创建账号"
                            onClicked:{
                                win.signup=!win.signup; win.page="login"; password.clear()
                                if (win.signup) nick.forceActiveFocus()
                                else if (user.text) password.forceActiveFocus()
                                else user.forceActiveFocus()
                            } }
                        Action { quiet:true; horizontalPadding:0; objectName:"cancelRecovery"; visible:win.recovering && host.enabled && !access.welcome; text:"返回登录"; onClicked:{win.recovering=false;password.clear();recovery.clear();access.focusField()} }
                        Item { Layout.fillWidth:true }
                            Action { quiet:true; horizontalPadding:0; visible:host.enabled && (!chat.accounts || !!win.certificate); text:"连接设置"; objectName:"networkSetup"; onClicked:win.advanced() }
                        }
                        Caption {
                            visible:!chat.secure
                            text:"测试连接。服务器可读取聊天内容。"
                            wrapMode:Text.Wrap; Layout.fillWidth:true
                        }
                    }
                }
            }
            ColumnLayout {
                spacing:0
                Rectangle {
                    color:t.panel
                    Layout.fillWidth:true
                    implicitHeight:t.bar; visible:!!chat.peer; objectName:"chatHeader"
                    Item { id:strip; z:1; width:parent.width; height:3; anchors.bottom:parent.bottom }
                    Rectangle { anchors.bottom:parent.bottom; width:parent.width; height:1; color:t.line }
                    RowLayout {
                        anchors.fill:parent; anchors.leftMargin:win.inset-8; anchors.rightMargin:win.inset-4; spacing:4
                    ItemDelegate {
                        objectName:"openDetails"; Accessible.name:"聊天详情"; Layout.fillWidth:true; enabled:chat.accounts && !!chat.peer
                        background:Rectangle { color:parent.hovered || parent.visualFocus ? t.over : Qt.alpha(t.over,0); radius:t.corner
                            Behavior on color { enabled:!t.switching; ColorAnimation { duration:t.hover; easing.type:t.curve } } }
                        contentItem:RowLayout {
                            spacing:12
                                GroupAvatar { t:win.colors; visible:win.inGroup; faces:win.inGroup ? chat.group.faces || [] : []
                                    key:win.inGroup ? "g/"+chat.peer : ""; name:chat.secure ? chat.title : ""; glyph:win.inGroup ? chat.group.avatar || "" : "" }
                                Avatar { t:win.colors; visible:!!chat.peer && !win.inGroup; name:chat.secure ? chat.title : chat.peer
                                    key:chat.accounts ? "p/"+chat.peer : chat.peer; online:chat.accounts && !!chat.contact.online
                                    glyph:chat.accounts ? chat.contact.avatar || "" : "" }
                            ColumnLayout {
                                Layout.fillWidth:true; spacing:3
                                Heading { Layout.fillWidth:true; elide:Text.ElideRight; font.pixelSize:16; text:chat.secure ? chat.title : chat.peer }
                                Caption { Layout.fillWidth:true; elide:Text.ElideRight
                                visible:!!text
                                text:!chat.peer ? "" : win.inGroup ? (chat.group.members||[]).length+" 位成员" :
                                     chat.accounts ? (chat.contact.online ? "在线" : "离线") : "" }
                            }
                        }
                        onClicked:win.showInfo()
                    }
                    Item {
                        id:noticeDock
                        visible:toast.docked; implicitWidth:toast.width; implicitHeight:t.bar-4
                    }
                    Item {
                        id:flight
                        visible:transfer.docked
                        readonly property int reserve:244+(noticeDock.visible ? noticeDock.width+4 : 0)+
                                                       (down.visible ? down.width+4 : 0)
                        readonly property int space:parent.width-reserve
                        implicitWidth:space<(transfer.elsewhere ? 98 : 82) ? t.button : Math.min(145,space)
                        implicitHeight:t.bar-4
                    }
                    Icon {
                        id:down; objectName:"downToLatest"
                        enabled:!stream.detached && !stream.atYEnd && stream.count>0 && stream.contentHeight>stream.height
                        visible:opacity>0 && (enabled || !switcher.running); opacity:enabled ? 1 : 0
                        Behavior on opacity { enabled:!switcher.running; NumberAnimation { duration:t.select; easing.type:t.curve } }
                        symbol:"down"; tint:t.accent; text:"回到最新"
                        onClicked:stream.latest()
                    }
                    Icon { symbol:"search"; text:"搜索聊天记录  "+localSearch.nativeText; visible:chat.accounts && !!chat.peer && (!win.inGroup || !chat.group.invited); onClicked:historyDialog.open() }
                    Icon {
                        symbol:"ellipsis"; objectName:"moreChat"; text:"更多操作"; visible:chat.accounts && !!chat.peer
                        onClicked:conversationTools.near(this)
                        PopupList {
                            id:conversationTools; objectName:"chatActions"
                            readonly property var current:!chat.accounts ? ({}) : win.inGroup ? chat.group : chat.contact
                            readonly property bool manage:chat.accounts && (!win.inGroup || !!chat.group.joined)
                            Choice { symbol:win.inGroup ? "users" : "user-round"; text:win.inGroup ? "群资料" : "联系人资料"
                                visible:win.inGroup || !!conversationTools.current.account; onTriggered:win.showInfo() }
                            Choice { symbol:"shield-check"; text:"安全号码与二维码"; visible:chat.accounts && !win.inGroup && !!chat.number; onTriggered:safety.open() }
                            Choice { symbol:conversationTools.current.pinned ? "unpin" : "pin"; visible:conversationTools.manage
                                text:conversationTools.current.pinned ? "取消置顶" : "置顶聊天"
                                onTriggered:chat.settings(!conversationTools.current.pinned,!!conversationTools.current.muted) }
                            Choice { symbol:conversationTools.current.muted ? "bell" : "bell-off"; visible:conversationTools.manage
                                text:conversationTools.current.muted ? "取消静音" : "消息静音"
                                onTriggered:chat.settings(!!conversationTools.current.pinned,!conversationTools.current.muted) }
                            Choice { symbol:"trash"; danger:true; separate:true; visible:conversationTools.manage
                                text:"清空本机记录"; onTriggered:clearDialog.ask() }
                        }
                    }
                    }
                }
                Rectangle {
                    id:trustBar
                    visible:chat.secure && !!chat.peer && !win.inGroup && ["new","changed"].includes(chat.trust)
                    readonly property bool changed:chat.secure && chat.trust==="changed"
                    Layout.fillWidth:true; implicitHeight:trustContent.implicitHeight+14
                    color:changed ? (t.dark ? "#47262a" : "#fff0eb") : t.wash
                    RowLayout {
                        id:trustContent
                        x:15; y:7; width:parent.width-30; spacing:9
                        Glyph {
                            symbol:trustBar.changed ? "alert" : "lock-keyhole"
                            tint:trustBar.changed ? t.danger : t.accent; Layout.preferredWidth:20; Layout.preferredHeight:20
                        }
                        Label {
                            Layout.fillWidth:true; wrapMode:Text.Wrap; textFormat:Text.PlainText
                            font.pixelSize:t.caption; color:trustBar.changed ? t.danger : t.ink
                            text:trustBar.changed ? "对方的设备身份已变化。已暂停发送，请先向本人确认。" :
                                "第一次聊天，请确认这是"+(chat.accounts && chat.contact.username ? " @"+chat.contact.username+" " : "对方")+"的设备。"
                        }
                        Action {
                            visible:chat.secure && chat.trust==="new"; objectName:"acceptContact"
                            primary:true; text:"信任此设备"; onClicked:{ chat.accept(); body.forceActiveFocus() }
                        }
                        Action { visible:chat.secure && !!chat.number; text:"安全号码"; quiet:true; onClicked:safety.open() }
                        Action {
                            visible:chat.accounts && trustBar.changed; objectName:"replaceContact"
                            danger:true; text:"核对新设备"; onClicked:rotation.open()
                        }
                    }
                }
                RowLayout {
                    visible:win.inGroup && !win.alone && !chat.group.invited && !chat.group.canSend
                    Layout.fillWidth:true; Layout.leftMargin:18; Layout.rightMargin:14; Layout.topMargin:6
                    Glyph { symbol:"lock-keyhole"; tint:t.warning; Layout.preferredWidth:18; Layout.preferredHeight:18 }
                    Caption {
                        Layout.fillWidth:true; wrapMode:Text.Wrap
                        text:!win.inGroup ? "" : chat.group.dissolved ? "此群已解散，本机聊天记录仍可查看。" :
                             !chat.group.joined ? "你已离开此群。" : "暂时无法发送。请先检查群成员和设备身份。"
                    }
                    Action {
                        text:"查看成员"; quiet:true
                        visible:win.inGroup && !!chat.group.joined
                        onClicked:memberDialog.open()
                    }
                }
                Item {
                    Layout.fillWidth:true; Layout.fillHeight:true; Layout.minimumHeight:70
                    Column {
                        visible:!chat.peer; anchors.centerIn:parent; spacing:14
                        Brand { t:win.colors; anchors.horizontalCenter:parent.horizontalCenter; width:58; height:58 }
                        Heading { anchors.horizontalCenter:parent.horizontalCenter; text:"CipherChat" }
                        Caption {
                            anchors.horizontalCenter:parent.horizontalCenter; font.pixelSize:t.body
                            text:inbox.count>0 ? "从左侧选择好友或群聊" : searchBox.text ? "换个关键词试试" : "添加好友，开始第一次聊天"
                        }
                        Action { visible:chat.accounts && inbox.count===0 && !searchBox.text; anchors.horizontalCenter:parent.horizontalCenter
                            text:"添加好友"; primary:true; onClicked:win.page="contacts" }
                    }
                    Rectangle {
                        z:1; anchors.centerIn:parent; width:Math.min(parent.width-32,344); height:invite.implicitHeight+40
                        readonly property bool joining:win.inGroup && !!chat.group.invited
                        visible:joining || (win.alone && stream.count===0)
                        id:invitation; color:t.panel; radius:t.dialog
                        ColumnLayout {
                            id:invite; anchors.left:parent.left; anchors.right:parent.right; anchors.top:parent.top; anchors.margins:20
                            spacing:8
                            GroupAvatar {
                                t:win.colors; implicitWidth:56; implicitHeight:56; Layout.alignment:Qt.AlignHCenter
                                name:win.inGroup ? chat.title : ""; key:win.inGroup ? "g/"+chat.peer : ""
                                faces:win.inGroup ? chat.group.faces || [] : []; glyph:win.inGroup ? chat.group.avatar || "" : ""
                            }
                            Heading {
                                Layout.fillWidth:true; horizontalAlignment:Text.AlignHCenter
                                text:win.inGroup ? chat.title : ""; font.pixelSize:18; wrapMode:Text.Wrap
                                maximumLineCount:2; elide:Text.ElideRight
                            }
                            Caption {
                                Layout.fillWidth:true; wrapMode:Text.Wrap; horizontalAlignment:Text.AlignHCenter
                                text:!win.inGroup ? "" : invitation.joining ?
                                    "邀请你加入群聊 · "+(chat.group.members||[]).length+" 位成员" :
                                    (chat.group.offers||[]).length ? "等待 "+chat.group.offers.length+" 位好友接受邀请" : "邀请好友加入后就能聊天了"
                            }
                            RowLayout {
                                Layout.topMargin:8; Layout.alignment:Qt.AlignHCenter; spacing:8
                                Action { visible:invitation.joining; text:"拒绝"; onClicked:chat.groupAction("decline") }
                                Action { objectName:"acceptGroup"; visible:invitation.joining; primary:true; text:"接受邀请"; onClicked:chat.groupAction("accept") }
                                Action {
                                    visible:win.alone && memberDialog.editor
                                    objectName:"emptyGroupAction"; primary:true
                                    text:win.inGroup && (chat.group.offers||[]).length ? "查看邀请" : "邀请好友"
                                    onClicked:{
                                        if ((chat.group.offers||[]).length) memberDialog.open()
                                        else { groupForm.mode="invite"; groupForm.open() }
                                    }
                                }
                            }
                        }
                    }
                    Action {
                        id:resume; objectName:"latestHistory"
                        visible:stream.detached; text:"回到最新消息"
                        anchors.horizontalCenter:parent.horizontalCenter
                        anchors.bottom:parent.bottom; anchors.bottomMargin:8
                        onClicked:stream.latest()
                    }
                    ListView {
                        id:stream; reuseItems:true; boundsBehavior:Flickable.StopAtBounds; objectName:"conversationMessages"
                        // 不在旧会话的行号上异步准备气泡。
                        cacheBuffer:0
                        displayMarginBeginning:112; displayMarginEnd:112
                        anchors.fill:parent
                        anchors.leftMargin:Math.max(win.inset,(parent.width-1040)/2)
                        anchors.rightMargin:anchors.leftMargin
                        anchors.topMargin:4; anchors.bottomMargin:detached ? resume.height+16 : 8
                        spacing:0; clip:true
                        ScrollBar.vertical:ScrollBar { width:6; policy:ScrollBar.AsNeeded }
                        model:chat.messages
                        property bool aligning:false
                        NumberAnimation { id:switcher; target:stream; property:"opacity"; from:0.8; to:1; duration:motion.appear; easing.type:t.curve }
                        readonly property bool detached:chat.accounts && chat.detached
                        function showsFile(key) {
                            if (!visible || win.visibility===Window.Minimized) return false
                            for (const row of contentItem.children) {
                                if (!row.visible || !row.entry || !row.entry.file ||
                                    key!==row.entry.account+"/"+row.entry.id) continue
                                if (follow && row.index===count-1) return true
                                const bottom=row.y+row.height-contentY
                                return bottom>=42 && bottom<=height+1
                            }
                            return false
                        }
                        function latest(){
                            anchor.cancel()
                            follow=true
                            if(chat.accounts)chat.latestHistory()
                            settle()
                        }
                        function settle(){ if(follow){forceLayout(); if(contentHeight<=height) positionViewAtBeginning(); else positionViewAtEnd()} }
                        function alignLatest(){
                            if (aligning) {
                                Qt.callLater(alignLatest)
                                return
                            }
                            aligning=true
                            // 消息高度会随可见行改变，不能把它直接绑定到列表边距。
                            topMargin=count && contentHeight>0 ? Math.max(0,Math.floor(height-contentHeight)) : 0
                            if (follow && !moving && count) {
                                const last=itemAtIndex(count-1)
                                if (last && height>0) contentY=last.y+last.height-height
                                Qt.callLater(settle)
                            }
                            aligning=false
                        }
                        onContentHeightChanged:alignLatest()
                        onHeightChanged:alignLatest()
                        onWidthChanged:Qt.callLater(settle)
                        property bool follow:true
                        onContentYChanged:if(moving || dragging || flicking) follow=atYEnd
                        property string conversation:(win.inGroup?"g/":"p/")+chat.peer
                        onConversationChanged:{follow=true; Qt.callLater(settle)}
                        onMovementStarted:anchor.cancel()
                        onMovementEnded:follow=atYEnd
                        onCountChanged:Qt.callLater(alignLatest)
                        header:Item {
                            width:stream.width; height:chat.accounts && chat.older ? 38 : 0; visible:height>0
                            Action { anchors.centerIn:parent; objectName:"loadEarlier"; text:"加载更早记录"; onClicked:{stream.follow=false;chat.olderHistory()} }
                        }
                        Connections {
                            id:anchor; target:chat.messages
                            property string anchorId:""
                            property string author:""
                            property real offset
                            property Item pin
                            function cancel(){pin=null; anchorId=""}
                            function adjust(){
                                if(pin && pin.entry && pin.entry.id===anchorId && (pin.entry.author||"")===author &&
                                    !stream.follow && !stream.moving)stream.contentY=pin.y+pin.inset-offset
                            }
                            function finish(){
                                adjust()
                                cancel()
                            }
                            function onModelAboutToBeReset(){
                                cancel()
                                if(stream.follow)return
                                const item=stream.itemAt(10,stream.contentY+2) || stream.itemAtIndex(0)
                                if(item){
                                    anchorId=item.entry.id||""
                                    author=item.entry.author||""
                                    offset=item.y+item.inset-stream.contentY
                                }
                            }
                            function onModelReset(){
                                if(stream.follow)Qt.callLater(stream.settle)
                                else if(anchorId)Qt.callLater(anchor.restore)
                            }
                            function restore(){
                                if(stream.follow || !anchorId)return
                                const id=anchorId,sender=author
                                stream.forceLayout()
                                for(let i=0;i<stream.count;i++){
                                    const row=stream.model.data(stream.model.index(i,0),256)
                                    if(!row || row.id!==id || (row.author||"")!==sender)continue
                                    stream.positionViewAtIndex(i,ListView.Center)
                                    stream.forceLayout()
                                    pin=stream.itemAtIndex(i)
                                    adjust()
                                    Qt.callLater(anchor.finish)
                                    return
                                }
                                cancel()
                            }
                        }
                        Connections {
                            target:anchor.pin
                            function onYChanged(){anchor.adjust()}
                            function onInsetChanged(){anchor.adjust()}
                        }
                        delegate: Item {
                            required property var entry
                            id:line; objectName:"messageRow"
                            property bool pooled:false
                            visible:!pooled && index>=0 && (!chat.accounts || entry.account===chat.peer)
                            enabled:visible
                            required property int index
                            readonly property bool member:win.inGroup && !entry.mine
                            readonly property int gap:entry.joinedAbove ? 3 : 10
                            readonly property real inset:bubble.y
                            width:stream.width; height:bubble.y+bubble.height
                            transform:Translate { id:lift }
                            ParallelAnimation {
                                id:arrival
                                NumberAnimation { target:line; property:"opacity"; from:0.22; to:1; duration:t.appear; easing.type:t.curve }
                                NumberAnimation { target:lift; property:"y"; from:9; to:0; duration:t.appear; easing.type:t.curve }
                            }
                            ListView.onAdd:if (stream.follow && win.visible && win.visibility!==Window.Minimized &&
                                win.openSession && win.page==="chat" && !t.reduced) arrival.restart()
                            ListView.onReused:{ pooled=false; bubble.animate=true }
                            ListView.onPooled:{
                                pooled=true
                                if(anchor.pin===line)anchor.cancel()
                                bubble.animate=false
                                arrival.stop(); opacity=1; lift.y=0
                                bubble.editor.deselect()
                                actions.focusReply=false
                                if (actions.visible) actions.close()
                            }
                            Column {
                                id:labels; width:parent.width
                                topPadding:entry.divider && line.index>0 ? 11 : 0
                                Caption {
                                    visible:!!entry.divider; anchors.horizontalCenter:parent.horizontalCenter
                                    text:entry.divider||""; topPadding:5; bottomPadding:5; leftPadding:13; rightPadding:13
                                    background:Rectangle { radius:14; color:Qt.alpha(t.panel,0.83) }
                                }
                                Item {
                                    width:parent.width; height:30; visible:!!entry.boundary
                                    Rectangle { width:parent.width; height:1; y:15; color:Qt.alpha(t.accent,0.22) }
                                    Caption { anchors.centerIn:parent; text:"以下为未读消息"; color:t.accent; leftPadding:12; rightPadding:12
                                        background:Rectangle { radius:6; color:t.paper } }
                                }
                            }
                            Loader {
                                active:line.member && !entry.joinedBelow
                                width:34; height:34; anchors.bottom:parent.bottom
                                sourceComponent:Avatar {
                                    t:win.colors; key:entry.author ? "p/"+entry.author : ""
                                    name:entry.sender || ""; glyph:entry.avatar || ""
                                }
                            }
                            activeFocusOnTab:true
                            Keys.onMenuPressed:actions.near(bubble)
                            Keys.onPressed:event=>{if(event.key===Qt.Key_F10 && event.modifiers & Qt.ShiftModifier){actions.near(bubble);event.accepted=true}}
                            HoverHandler { id:over }
                            Icon {
                                symbol:"ellipsis"; text:"消息操作"; objectName:"messageMore"
                                x:entry.mine ? bubble.x-width : bubble.x+bubble.width
                                y:bubble.y; visible:over.hovered || line.activeFocus || activeFocus
                                onClicked:actions.near(this)
                            }
                            Bubble {
                                id:bubble
                                t:win.colors; note:entry; group:win.inGroup;
                                y:labels.height+line.gap
                                x:entry.mine ? parent.width-width : line.member ? 42 : 0
                                limit:Math.min(576,parent.width*0.78,parent.width-(line.member ? 82 : 40))
                                quote:chat.accounts && entry.reply ? chat.reference(entry.reply,win.inGroup) : ""
                                canSave:line.enabled && file && chat.accounts && chat.attachments && !chat.fileBusy && !chat.fileRetry && win.openSession
                                onSave:if (canSave) attachmentExport.suggest(entry)
                                onPreview:lightbox.showImage(entry)
                                border.color:line.visualFocus ? t.accent : "transparent"
                                ContextMenu.menu: PopupList {
                                    id:actions; objectName:"messageMenu"
                                    property bool focusReply:false
                                    onClosed:{
                                        if (focusReply && line.visible && win.openSession && body.visible && chat.quote)
                                            body.forceActiveFocus()
                                        focusReply=false
                                    }
                                    Choice { objectName:"chooseReply"; symbol:"reply"; text:"回复"; visible:chat.accounts && !!entry.id && (!win.inGroup || !!chat.group.joined)
                                        onTriggered:{
                                            actions.focusReply=actions.visible
                                            chat.quoteMessage(entry.id,entry.body)
                                            body.forceActiveFocus()
                                        } }
                                    Choice { symbol:"copy"; objectName:"copyMessage"; text:bubble.editor.selectedText?"复制选中内容":entry.file?"复制文件名":"复制"
                                        onTriggered:{if(!bubble.editor.selectedText)bubble.editor.selectAll();bubble.editor.copy();bubble.editor.deselect()} }
                                    Choice { symbol:"folder"; text:"另存为"; objectName:"saveAttachment"; visible:bubble.canSave
                                        onTriggered:attachmentExport.suggest(entry) }
                                    Choice { symbol:"send"; visible:chat.secure && !!entry.retry; text:"重试"; onTriggered:chat.retry(entry.id) }
                                    Choice { symbol:"send"; objectName:"resendMessage"
                                        visible:chat.accounts && !!entry.resend && (!win.inGroup || !!chat.group.canSend)
                                        text:win.inGroup ? "作为新消息发送" : "重新发送"
                                        onTriggered:if (win.inGroup) resendGroup.ask(entry.id)
                                                    else if (!chat.resend(entry.id)) win.inform("消息状态已变化，请重新查看。") }
                                Choice { symbol:"info"; objectName:"openMessageInfo"; separate:true
                                    visible:chat.secure && !!entry.mine && !!entry.id; text:"消息详情"; onTriggered:win.showDelivery(entry.id) }
                                }
                            }
                        }
                    }
                }
                Item {
                    id:noticeBand
                    visible:toast.chatting && !toast.docked
                    Layout.fillWidth:true; implicitHeight:toast.implicitHeight+8
                }
                Item {
                    id:errors
                    visible:transfer.active && !transfer.docked
                    Layout.fillWidth:true
                    Layout.leftMargin:Math.max(win.inset,(pages.width-1040)/2); Layout.rightMargin:Layout.leftMargin
                    Layout.bottomMargin:inputBar.visible ? 0 : 16
                    implicitHeight:transfer.height
                }
                Rectangle {
                    id:transfer; objectName:"transfer"
                    readonly property bool active:!!win.dropError || (chat.accounts && !!chat.fileStatus)
                    readonly property bool problem:!!win.dropError || (chat.accounts && !chat.fileBusy && !!chat.fileStatus)
                    readonly property bool docked:active && !problem && !!chat.peer
                    readonly property bool small:docked && width<134
                    readonly property bool elsewhere:!win.dropError && chat.accounts && chat.fileElsewhere
                    readonly property string status:win.dropError || (chat.accounts ? chat.fileStatus : "")
                    readonly property string description:elsewhere ? "其他聊天 · "+status : status
                    readonly property string cancel:elsewhere ? "取消其他聊天的传输" : "取消传输"
                    // 传输进度不挤动正在阅读或点选的文件。
                    parent:docked ? flight : errors
                    visible:active
                    width:parent ? parent.width : 0; height:transferRow.implicitHeight+8
                    anchors.verticalCenter:parent.verticalCenter
                    color:docked ? "transparent" : Qt.alpha(t.panel,0.92)
                    radius:12
                    RowLayout {
                        id:transferRow; x:transfer.docked ? 0 : 10; width:parent.width-(transfer.docked ? 0 : 16)
                        y:4; spacing:transfer.docked ? 4 : 8
                        Glyph { symbol:transfer.problem ? "alert" : "file"
                            visible:!transfer.docked
                            tint:transfer.problem ? t.warning : t.accent
                            Layout.preferredWidth:18; Layout.preferredHeight:18 }
                        ColumnLayout {
                            Layout.fillWidth:true; spacing:transfer.docked ? 1 : 5
                            visible:!transfer.docked || transfer.width>=82
                            Caption {
                                objectName:"fileContext"
                                Layout.fillWidth:true
                                visible:transfer.docked && transfer.elsewhere && transfer.width>=98
                                text:"其他聊天"; font.pixelSize:t.small
                                horizontalAlignment:Text.AlignRight
                            }
                            Caption {
                                objectName:"fileCaption"
                                Layout.fillWidth:true
                                text:!transfer.docked ? transfer.description :
                                      transfer.small ? (transfer.status.match(/\d+%$/) || ["传输中"])[0] : transfer.status
                                wrapMode:Text.Wrap; color:transfer.problem ? t.warning : t.accent
                                horizontalAlignment:transfer.docked ? Text.AlignRight : Text.AlignLeft
                            }
                            Item { id:track; visible:!transfer.docked && !transfer.problem; Layout.fillWidth:true; implicitHeight:4 }
                            Rectangle {
                                visible:transfer.active && !transfer.problem
                                Accessible.role:Accessible.ProgressBar
                                Accessible.name:transfer.description
                                parent:transfer.docked ? strip : track
                                anchors.fill:parent
                                color:transfer.docked ? t.wash : t.line; radius:2; clip:true
                                Rectangle {
                                    id:progress; objectName:"progress"
                                    readonly property bool busy:chat.accounts && chat.fraction<0
                                    property real amount:chat.accounts ? Math.max(0,Math.min(1,chat.fraction)) : 0
                                    Behavior on amount { NumberAnimation { duration:motion.press; easing.type:t.curve } }
                                    height:parent.height; radius:2; color:t.solid
                                    width:parent.width*(busy ? 0.28 : amount)
                                    property real phase:0
                                    x:busy ? (t.reduced ? (parent.width-width)/2 : phase*(parent.width+width)-width) : 0
                                    NumberAnimation on phase {
                                        running:progress.visible && progress.busy && !t.reduced
                                        from:0; to:1; duration:960; loops:Animation.Infinite
                                    }
                                }
                            }
                        }
                        Action { visible:!win.dropError && chat.accounts && chat.fileRetry; text:"重试"; quiet:true
                            enabled:chat.accounts && chat.attachments; onClicked:chat.retryFile() }
                        Icon {
                            objectName:"stopTransfer"
                            symbol:transfer.problem ? "x" : "stop"
                            size:transfer.problem ? 17 : 20
                            text:transfer.small ? transfer.cancel+" · "+transfer.status :
                                 !win.dropError && chat.accounts && (chat.fileBusy || chat.fileRetry) ? transfer.cancel : "关闭提示"
                            onClicked:{
                                if(win.dropError) win.dropError=""
                                else if(chat.fileBusy || chat.fileRetry) chat.cancelFile()
                                else chat.dismissFile()
                            }
                        }
                    }
                }
                Rectangle {
                    visible:!!chat.peer && (!win.inGroup || (!!chat.group.joined && !win.alone))
                    Layout.fillWidth:true; Layout.margins:Math.max(win.inset,(pages.width-1040)/2); Layout.topMargin:4; Layout.bottomMargin:16
                    id:inputBar
                    objectName:"inputBar"
                    property real space:replying.visible ? 42 : 0
                    Behavior on space {
                        enabled:win.openSession && !switcher.running && !t.reduced
                        NumberAnimation { duration:t.select; easing.type:t.curve }
                    }
                    implicitHeight:compose.height+14+Math.round(space)
                    color:t.panel; radius:16
                    border.color:body.activeFocus ? Qt.alpha(t.accent,0.8) : t.line
                    Behavior on border.color { ColorAnimation { duration:t.hover; easing.type:t.curve } }
                    RowLayout {
                        id:replying; visible:chat.accounts && !!chat.quote
                        x:14; y:4; width:parent.width-22; height:Math.round(inputBar.space); spacing:10
                        clip:true; opacity:inputBar.space/42
                        Rectangle { implicitWidth:3; implicitHeight:24; radius:2; color:t.accent }
                        Glyph { symbol:"reply"; tint:t.accent; implicitWidth:17; implicitHeight:17 }
                        Caption {
                            objectName:"replyLabel"; color:t.accent; font.pixelSize:t.caption; font.weight:t.bold
                            Layout.maximumWidth:Math.max(72,Math.floor(replying.width*0.28)); elide:Text.ElideRight
                            text:!replying.visible ? "" : chat.recipientName==="我" ? "回复自己" :
                                chat.recipientName ? "回复 "+chat.recipientName : "回复消息"
                        }
                        Caption {
                            Layout.fillWidth:true; elide:Text.ElideRight; maximumLineCount:1; font.pixelSize:t.caption
                            text:replying.visible ? chat.quote.replace(/[\r\n]+/g," ") : ""
                        }
                        Icon { symbol:"x"; text:"取消回复  Esc"; size:17; onClicked:{ chat.quoteMessage("",""); body.forceActiveFocus() } }
                    }
                    RowLayout {
                        id:compose; width:parent.width-16; x:8; y:7+Math.round(inputBar.space); spacing:5
                        Icon {
                            symbol:"paperclip"; visible:chat.accounts && chat.attachments
                            text:needsCheck ? "发送文件前核对身份" : "附件"; objectName:"attachmentPicker"
                            Layout.alignment:Qt.AlignBottom
                            readonly property bool needsCheck:chat.accounts && !win.inGroup && chat.trust==="unverified" && !!chat.number
                            enabled:(win.canAttach || needsCheck) && !chat.fileBusy && !chat.fileRetry
                            onClicked:{
                                if (needsCheck) { safety.forFile=true; safety.open(); return }
                                attachmentPicker.target=chat.destination()
                                attachmentPicker.open()
                            }
                        }
                    ScrollView {
                        Layout.fillWidth:true; Layout.preferredHeight:Math.min(132,Math.max(38,body.contentHeight+16))
                        clip:true; ScrollBar.horizontal.policy:ScrollBar.AlwaysOff
                        TextArea {
                            ContextMenu.menu: PopupList {
                                objectName:"editorMenu"
                                Choice { symbol:"copy"; text:"复制"; visible:!!body.selectedText; onTriggered:body.copy() }
                                Choice { symbol:"x"; text:"剪切"; visible:!!body.selectedText; onTriggered:body.cut() }
                                Choice { symbol:"folder"; text:"粘贴"; visible:body.canPaste; onTriggered:body.paste() }
                                Choice { symbol:"menu"; text:"全选"; visible:body.length>0; onTriggered:body.selectAll() }
                            }
                            id:body; objectName:"composer"; padding:8; leftPadding:4; color:t.ink
                            onTextChanged:if (activeFocus) win.openCreated=false
                            font.pixelSize:t.message; textFormat:TextEdit.PlainText
                            selectionColor:t.accent; selectedTextColor:t.solidText; placeholderTextColor:t.muted
                            background:null; placeholderText:"写消息…"; wrapMode:TextEdit.Wrap
                            Keys.onPressed: event => {
                                if (event.key===Qt.Key_Escape && !inputMethodComposing && replying.visible) {
                                    chat.quoteMessage("","")
                                    event.accepted=true
                                    return
                                }
                                if (event.key!==Qt.Key_Return && event.key!==Qt.Key_Enter) return
                                if (inputMethodComposing) { event.accepted=true; return }
                                if (!(event.modifiers & Qt.ShiftModifier)) {
                                    event.accepted=true; if (send.enabled) send.clicked()
                                }
                            }
                        }
                    }
                    Icon { symbol:"send"; primary:enabled; animate:false; id:send; objectName:"sendMessage"; text:"发送"
                        Layout.alignment:Qt.AlignBottom; implicitWidth:38; implicitHeight:38; opacity:enabled ? 1 : 0.52
                        Behavior on opacity { enabled:targetValue===1; NumberAnimation { duration:t.hover; easing.type:t.curve } }
                        enabled:!!body.text.trim() && chat.state==="online" && (win.inGroup ? !!chat.group.canSend : !chat.secure || chat.trust==="verified" || chat.trust==="unverified")
                        onClicked:{ if (chat.send(body.text) !== false) { body.clear(); stream.latest() } body.forceActiveFocus() } }
                    }
                }
            }
            Preferences {
                id:configuration; objectName:"settings"; managed:win.systemReduced; t:win.colors; client:chat; prefs:win.preferences; gate:win.gate; info:win.info
                onProfile:profileDialog.open()
                onPassword:passwordDialog.open()
                onLock:lockForm.open()
                onSilence:toast.text=""
            }
            RowLayout {
                id:directory
                spacing:0
                readonly property var contacts:chat.accounts && visible ? chat.groupFriends : []
                readonly property var requests:chat.accounts && visible ? chat.requests : []
                readonly property bool blocked:chat.accounts && visible && chat.blocks.length>0
                readonly property string match:chat.accounts && visible && !!chat.match.account &&
                    query.text.trim().toLowerCase()===String(chat.match.username).toLowerCase() ? chat.match.account : ""
                readonly property var pending:match ? requests.find(p=>p.account===match) : null
                readonly property bool known:!!match && directory.contacts.some(p=>p.account===match)
                onVisibleChanged:if (visible && !win.pending && !directory.contacts.length) query.forceActiveFocus()
                component Person:RowLayout {
                    id:card
                    required property var person
                    spacing:12; Layout.fillWidth:true
                    Avatar {
                        t:win.colors; key:card.person.account ? "p/"+card.person.account : ""
                        name:card.person.name || ""; glyph:card.person.avatar || ""
                        online:!!card.person.online; implicitWidth:40; implicitHeight:40
                    }
                    ColumnLayout {
                        spacing:3; Layout.fillWidth:true
                        Label { Layout.fillWidth:true; elide:Text.ElideRight; textFormat:Text.PlainText
                            text:card.person.name || ""; color:t.ink; font.weight:t.bold }
                        Caption { Layout.fillWidth:true; elide:Text.ElideRight; text:"@"+(card.person.username || "") }
                    }
                }
                Rectangle {
                    Layout.preferredWidth:win.rosterWidth; Layout.fillHeight:true
                    color:t.panel
                    ColumnLayout {
                        anchors.fill:parent; spacing:0
                        RowLayout {
                            Layout.fillWidth:true; Layout.preferredHeight:t.bar
                            Layout.leftMargin:18; Layout.rightMargin:12
                            Heading { text:"联系人"; Layout.fillWidth:true }
                            Caption { text:directory.contacts.length+" 位" }
                        }
                        Lookup {
                            id:friends; objectName:"filterFriends"; results:contacts; hint:localSearch.nativeText
                            Layout.fillWidth:true; Layout.leftMargin:12; Layout.rightMargin:12; Layout.bottomMargin:10
                            placeholderText:"在好友中搜索"; font.pixelSize:t.caption
                            onTextEdited:first()
                            onChosen:row=>{ if (contacts.model[row]) win.talk(contacts.model[row].account) }
                        }
                        ListView {
                            id:contacts
                            Layout.fillHeight:true; Layout.fillWidth:true
                            clip:true; reuseItems:true; boundsBehavior:Flickable.StopAtBounds
                            model:{
                                const phrase=friends.text.trim().toLowerCase()
                                if (!phrase) return directory.contacts
                                return directory.contacts.filter(p=>[p.name,p.username].join(" ").toLowerCase().includes(phrase))
                            }
                            ScrollBar.vertical:ScrollBar { width:5 }
                            delegate:ItemDelegate {
                                id:friend
                                required property var modelData
                                objectName:"friendRow"
                                readonly property bool candidate:contactMenu.visible || (friends.choosing && ListView.isCurrentItem)
                                width:ListView.view.width; height:62; leftPadding:16; rightPadding:14
                                Accessible.name:modelData.name
                                hoverEnabled:true
                                background:Rectangle {
                                    color:friend.down ? t.pressed : t.over
                                    border.color:friend.candidate ? t.accent : "transparent"
                                    opacity:friend.candidate || friend.hovered || friend.visualFocus || friend.down ? 1 : 0
                                    Behavior on opacity { NumberAnimation { duration:t.hover; easing.type:t.curve } }
                                }
                                contentItem:Person {
                                    person:friend.modelData
                                    Icon {
                                        objectName:"friendDetails"; text:"查看资料"; symbol:"user-round"; size:18
                                        visible:friend.hovered || friend.visualFocus || hovered || activeFocus
                                        onClicked:friend.show()
                                    }
                                }
                                function talk() { win.talk(modelData.account) }
                                function show() {
                                    if (chat.peer!==modelData.account || win.inGroup) chat.select(modelData.account)
                                    win.showInfo()
                                }
                                onClicked:talk()
                                function showMenu() { contactMenu.near(friend) }
                                Keys.onMenuPressed:showMenu()
                                Keys.onPressed:event=>{if(event.key===Qt.Key_F10 && event.modifiers===Qt.ShiftModifier){showMenu();event.accepted=true}}
                                ContextMenu.menu:PopupList {
                                    id:contactMenu; objectName:"contactMenu"
                                    Choice { symbol:"message-circle"; text:"发消息"; onTriggered:friend.talk() }
                                    Choice { symbol:"user-round"; text:"查看资料"; onTriggered:friend.show() }
                                }
                            }
                            Caption { visible:contacts.count===0; y:32; anchors.horizontalCenter:parent.horizontalCenter
                                text:friends.text ? "没有匹配的好友" : "还没有添加好友" }
                        }
                    }
                }
                ScrollView {
                    id:requestsPage
                    Layout.fillWidth:true; Layout.fillHeight:true
                    contentWidth:availableWidth; contentHeight:social.implicitHeight+56; clip:true
                    ColumnLayout {
                        id:social
                        x:Math.round((requestsPage.availableWidth-width)/2); y:26
                        width:Math.min(612,requestsPage.availableWidth-48); spacing:16
                        Heading { text:"添加好友" }
                        RowLayout {
                            Layout.fillWidth:true; spacing:10
                            Field {
                                id:query; objectName:"findFriend"; Layout.fillWidth:true
                                property string submitted:""
                                function lookup() { submitted=text.trim(); if (submitted) chat.search(submitted) }
                                placeholderText:"输入完整用户名"; maximumLength:24; rightPadding:15
                                background:Rectangle { color:t.panel; radius:t.corner; border.color:query.activeFocus ? t.accent : t.line
                                    Behavior on border.color { ColorAnimation { duration:t.hover; easing.type:t.curve } } }
                                onAccepted:lookup()
                            }
                            Action { objectName:"lookup"; text:"查找"; primary:true; Layout.preferredHeight:40
                                enabled:!!query.text.trim(); onClicked:query.lookup() }
                        }
                        Person {
                            visible:!!directory.match && !directory.pending
                            person:chat.accounts ? chat.match : ({})
                            Action {
                                text:directory.known ? "发消息" : "发送申请"; quiet:true
                                objectName:directory.known ? "chatContact" : "sendContact"
                                onClicked:{
                                    if (directory.known) win.talk(directory.match)
                                    else chat.relate(directory.match,"request")
                                }
                            }
                        }
                        Caption {
                            text:chat.accounts && chat.searched && !chat.match.account && query.text.trim()===query.submitted ?
                                 "没有找到这个用户名" : ""
                            visible:!!text; Layout.fillWidth:true; wrapMode:Text.Wrap
                        }
                        Rectangle { Layout.fillWidth:true; implicitHeight:1; color:t.line; Layout.topMargin:6 }
                        Heading { text:"好友申请"; font.pixelSize:17 }
                        Caption { visible:!directory.requests.length; text:"暂无申请" }
                        Repeater {
                            model:directory.requests
                            delegate:Person {
                                required property var modelData
                                person:modelData
                                ContextMenu.menu:PopupList {
                                    Choice { symbol:"copy"; text:"复制用户名"; onTriggered:{handle.text=modelData.username;handle.selectAll();handle.copy();handle.clear()} }
                                    Choice { symbol:"users"; text:"接受"; visible:!!modelData.incoming; onTriggered:chat.relate(modelData.account,"accept") }
                                    Choice { symbol:"x"; danger:true; text:"拒绝"; visible:!!modelData.incoming; onTriggered:chat.relate(modelData.account,"reject") }
                                }
                                TextEdit { id:handle; visible:false; textFormat:TextEdit.PlainText }
                                Caption { visible:!modelData.incoming; text:"等待对方同意" }
                                Action { visible:!!modelData.incoming; text:"接受"; objectName:"acceptFriend"; primary:true; onClicked:chat.relate(modelData.account,"accept") }
                                Action { visible:!!modelData.incoming; text:"拒绝"; quiet:true; onClicked:chat.relate(modelData.account,"reject") }
                            }
                        }
                        Rectangle { visible:directory.blocked; Layout.fillWidth:true; implicitHeight:1; color:t.line; Layout.topMargin:6 }
                        Heading { visible:directory.blocked; text:"黑名单"; font.pixelSize:17 }
                        Repeater {
                            model:chat.accounts && directory.visible ? chat.blocks : []
                            delegate:Person {
                                required property var modelData
                                person:modelData
                                Action { text:"解除"; quiet:true; onClicked:chat.relate(modelData.account,"unblock") }
                            }
                        }
                    }
                }
            }
        }
    }
}
