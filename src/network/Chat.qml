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
    title:"CipherChat"
    readonly property var gate:typeof guard==="undefined" ? null : guard
    readonly property bool openSession:!gate || !gate.locked
    Connections {
        target:win.gate
        function onSwitched() { picker.close(); connection.close(); attachmentPicker.close(); attachmentExport.close(); scanFile.close(); portraitPicker.close(); lightbox.hide() }
    }
    Shortcut { sequence:"Ctrl+L"; enabled:!!win.gate && win.gate.enabled; onActivated:win.gate.lock() }
    font.family: t.family
    font.pixelSize: t.body
    font.hintingPreference: Font.PreferVerticalHinting
    Settings { id: prefs; property int paper:1; property int alerts:2; property bool reduced:false; property bool night: false }
    property alias wallpaper: prefs.paper
    Native.FileDialog {
        id:portraitPicker
        property string key
        title:"选择仅在本机显示的头像"
        nameFilters:["图片 (*.png *.jpg *.jpeg)"]
        onAccepted:if (win.openSession && chat.state==="online") win.savePortrait(key,selectedFile)
    }
    property string photoError
    function savePortrait(key,url) {
        if (win.openSession && t.art) photoError=t.art.replace(key,url)
    }
    component PhotoTools: RowLayout {
        required property string account
        Layout.alignment:Qt.AlignHCenter
        Action {
            quiet:true; text:"选择本机头像"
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
        id: prefsNet
        location:chat.accounts ? chat.preferences : ""
        category:"connection"
        property string address:"127.0.0.1"
        property int number:8443
        property string mode:"builtin"
        property string path:""
        property string username:""
    }
    readonly property bool bundled:chat.accounts && chat.bundled
    readonly property string certificate:prefsNet.mode==="custom" ? prefsNet.path :
                                         prefsNet.mode==="builtin" && bundled ? ":/trust/ca.pem" : ""
    function advanced() {
        host.text=prefsNet.address
        port.text=String(prefsNet.number)
        if (prefsNet.mode==="custom") custom.checked=true
        else built.checked=true
        ca.text=prefsNet.path
        connection.open()
    }
    Native.FileDialog {
        id:picker
        title:"选择可信 CA 的公开证书"
        nameFilters:["PEM 证书 (*.pem *.crt *.cer)","所有文件 (*)"]
        onAccepted:ca.text=chat.accounts ? chat.local(selectedFile) : decodeURIComponent(selectedFile.toString().replace("file:///",""))
    }
    Sheet {
        id:connection; objectName:"connection"; anchors.centerIn:parent; modal:true; width:416; padding:22
        background:Rectangle { radius:16; color:t.panel; border.color:t.line }
        contentItem:ColumnLayout {
            spacing:10
            Heading { text:"高级连接设置" }
            Caption { text:"服务器地址与端口" }
            RowLayout {
                Field { id:host; objectName:"address"; Layout.fillWidth:true; enabled:chat.state==="offline"; maximumLength:253 }
                Field { id:port; objectName:"port"; Layout.preferredWidth:84; validator:IntValidator { bottom:1; top:65535 } }
            }
            Caption { text:"信任来源" }
            RadioButton { id:built; text:"内置 CA 证书"; checked:true; palette.windowText:t.ink }
            RadioButton { id:custom; objectName:"custom"; text:"自定义 CA 证书"; palette.windowText:t.ink }
            RowLayout {
                visible:custom.checked
                Field { id:ca; objectName:"path"; Layout.fillWidth:true; placeholderText:"PEM 公开证书路径" }
                Action { text:"浏览…"; onClicked:picker.open() }
            }
            Caption { Layout.fillWidth:true; wrapMode:Text.Wrap
                text:custom.checked ? "只选择管理员提供并已核对的公开证书。切换服务器前请确认地址。" :
                     win.bundled ? "已随客户端提供。连接时会验证服务器名称和证书。" : "当前版本未内置 CA，请选择自定义证书后再登录。" }
            RowLayout {
                Action { objectName:"defaults"; text:"恢复默认"; onClicked:{host.text="127.0.0.1";port.text="8443";built.checked=true;ca.clear()} }
                Item { Layout.fillWidth:true }
                Action { text:"取消"; onClicked:connection.reject() }
                Action { objectName:"apply"; text:"保存"; enabled:host.enabled && !!host.text.trim() && port.acceptableInput && (!custom.checked || !!ca.text.trim())
                    onClicked:{
                        password.clear(); recovery.clear()
                        prefsNet.address=host.text.trim(); prefsNet.number=Number(port.text)
                        prefsNet.mode=custom.checked?"custom":"builtin"; prefsNet.path=ca.text.trim()
                        prefsNet.sync(); connection.accept()
                    }
                }
            }
            Action { visible:chat.accounts && !win.signup && !win.recovering; text:"原设备已丢失"; onClicked:{
                connection.reject(); win.recovering=true; win.page="login"; password.clear(); recovery.clear()
            } }
        }
    }
    readonly property var info:chat.secure ? chat.security || ({}) : ({})
    Binding { target:chat.secure ? chat : null; property:"notification"; value:prefs.alerts }
    Connections {
        target:chat; ignoreUnknownSignals:true
        function onBanner(text) {
            if (win.openSession && prefs.alerts!==3) { toast.text=text; toastTimer.restart() }
        }
    }
    Timer { id:toastTimer; interval:3500; onTriggered:toast.text="" }
    Label {
        id:toast; visible:text!=="" && win.openSession && !memberDialog.visible && !details.visible; z:105
        anchors.horizontalCenter:parent.horizontalCenter; y:win.height-height-99; padding:10
        width:Math.min(implicitWidth,parent.width-100); elide:Text.ElideRight; maximumLineCount:1
        color:t.ink; textFormat:Text.PlainText
        background:Rectangle { radius:12; color:t.wash; border.color:t.accent }
    }
    readonly property bool systemReduced: typeof reducedMotion!=="undefined" && reducedMotion
    readonly property var motion: t
    component Sheet: Dialog {
        enter:Transition { NumberAnimation { property:"opacity"; from:0; to:1; duration:motion.popup } }
        exit:Transition { NumberAnimation { property:"opacity"; from:1; to:0; duration:motion.popup } }
    }
    property alias night: prefs.night
    readonly property var colors:t
    Theme { id:t; dark:prefs.night; art:chat.accounts ? chat.art : null; reduced:prefs.reduced || win.systemReduced || Qt.application.arguments.includes("--reduce-motion") }
    background: Rectangle { color:t.canvas }
    palette.window:t.panel
    palette.highlightedText:t.solidText
    component Icon: Tool { theme:t }
    component PopupList: Menu {
        width:204; padding:5
        background:Rectangle { radius:10; color:t.panel; border.color:t.line }
    }
    component Choice: MenuItem {
        id:choice
        required property string symbol
        property bool danger:false
        implicitHeight: visible ? 34 : 0
        enabled:visible
        contentItem:RowLayout {
            Glyph { symbol:choice.symbol; tint:choice.danger ? (t.dark?"#ffa7a4":"#a22929") : t.ink; Layout.preferredWidth:17; Layout.preferredHeight:17 }
            Label { Layout.fillWidth:true; leftPadding:5; text:choice.text; color:choice.danger ? (t.dark?"#ffa7a4":"#a22929") : t.ink }
        }
        background:Rectangle { radius:6; color:choice.highlighted?t.wash:"transparent" }
    }
    Sheet {
        id:relation
        title:operation==="block" ? "确认加入黑名单？":"确认移除好友？"
        property string account
        property string operation
        anchors.centerIn:parent; modal:true; standardButtons:Dialog.Ok | Dialog.Cancel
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
    readonly property bool inGroup: chat.accounts && chat.groupSelected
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
            win.dropError=""
            target=chat.destination()
            label=chat.title
            files=event.urls
            issue=!target ? "请先选择可发送的会话并核验身份" :
                  chat.fileBusy || chat.fileRetry ? "请先完成当前传输" : chat.checkFiles(files)
        }
        onDropped: event => {
            if (issue || !target || target!==chat.destination() || chat.fileBusy || chat.fileRetry) {
                win.dropError=issue || "会话或身份发生变化，请重新拖入"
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
        standardButtons:Dialog.Ok | Dialog.Cancel
        contentItem:Column {
            spacing:8
            Label { width:parent.width; textFormat:Text.PlainText; wrapMode:Text.Wrap
                text:"向 "+landing.label+" 发送 "+landing.files.length+" 个文件？" }
            Repeater {
                model:batch.visible ? landing.files : []
                delegate:Caption {
                    required property var modelData
                    width:parent.width; elide:Text.ElideMiddle
                    text:decodeURIComponent(String(modelData).split("/").pop())
                }
            }
        }
        onAccepted:if (win.openSession && landing.target===chat.destination()) chat.submitFiles(landing.files,landing.target)
    }
    Native.FileDialog {
        id: attachmentPicker
        property string target
        title: "选择要加密发送的文件"
        fileMode: Native.FileDialog.OpenFile
        onAccepted: if (win.openSession) chat.submitFiles([selectedFile],target)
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
        title: "另存为 · 导出文件不受本地加密历史保护"
        fileMode: Native.FileDialog.SaveFile
        onAccepted: if (win.openSession && destination===chat.peer) chat.saveFile(message,selectedFile)
    }
    Sheet {
        id:lightbox; objectName:"imageViewer"
        anchors.centerIn:parent
        width:Math.min(610,win.width-80)
        height:Math.min(474,win.height-64)
        modal:true
        property string dataUrl
        function showImage(note) {
            if (!win.openSession || !note.fileVerified || !note.filePreview) return
            title=note.body
            dataUrl=note.filePreview
            open()
        }
        function hide() { dataUrl=""; title=""; close() }
        onClosed:{dataUrl="";title=""}
        background:Rectangle { color:t.panel; radius:t.dialog }
        contentItem:ColumnLayout {
            Image { source:lightbox.dataUrl; Layout.fillHeight:true; Layout.fillWidth:true
                fillMode:Image.PreserveAspectFit; cache:false; smooth:true }
            RowLayout {
                Caption { text:"已认证的本机缩略图"; Layout.fillWidth:true }
                Action { text:"关闭"; onClicked:lightbox.close() }
            }
        }
    }
    function showDelivery(id) {
        chat.groupDetails(id)
        deliveryDialog.open()
    }
    property bool signup: false
    property bool recovering: false
    onPageChanged: {
        toast.text=""
        if (page==="settings" && chat.secure) chat.audit()
        chat.reading = page === "chat" && win.active
        if (page!=="chat") dropError=""
    }
    onActiveChanged: chat.reading = page === "chat" && win.active
    component Caption: Label { color: t.muted; font.pixelSize:t.small; textFormat: Text.PlainText }
    component Heading: Label { color: t.ink; font.pixelSize:t.heading; font.weight:t.bold; textFormat:Text.PlainText }
    component DialogHeading: Label {
        color:t.ink; font.pixelSize:18; font.bold:true; padding:14; textFormat:Text.PlainText
        background:Rectangle { color:t.panel; radius:14 }
    }
    component Action: Button {
        id: button
        property bool primary: false
        property bool danger: false
        property bool quiet: false
        implicitWidth: Math.max(54, implicitContentWidth + leftPadding + rightPadding)
        implicitHeight: t.button
        horizontalPadding: 14
        hoverEnabled: true
        scale: down ? 0.97 : 1
        opacity: enabled ? 1 : 0.52
        Behavior on scale { NumberAnimation { duration:t.press; easing.type:t.curve } }
        contentItem: Label {
            text:button.text
            textFormat:Text.PlainText
            color:button.primary ? t.solidText : button.danger ? t.danger : button.quiet ? t.accent : button.palette.buttonText
            horizontalAlignment:Text.AlignHCenter
            verticalAlignment:Text.AlignVCenter
            font:button.font
            elide:Text.ElideRight
        }
        background: Rectangle {
            radius:t.corner
            color:button.primary ? t.solid : button.down ? t.pressed : button.hovered ? t.wash : button.quiet ? "transparent" : t.sunken
            border.color: button.visualFocus ? t.accent : "transparent"
            opacity:button.primary && button.hovered ? 0.88 : 1
            Behavior on color { ColorAnimation { duration:button.down ? t.press : t.hover; easing.type:t.curve } }
        }
    }
    component Field: TextField {
        id: field
        implicitHeight: 40
        leftPadding: 13
        rightPadding: 12
        color:t.ink
        placeholderTextColor:t.muted
        selectedTextColor:t.solidText
        selectionColor:t.accent
        background: Rectangle {
            radius:t.corner
            color:field.activeFocus ? t.panel : t.sunken
            border.color:field.activeFocus ? t.accent : field.hovered ? t.line : "transparent"
            Behavior on border.color { ColorAnimation { duration:t.hover; easing.type:t.curve } }
            Behavior on color { ColorAnimation { duration:t.hover; easing.type:t.curve } }
        }
    }
    property bool switching:false
    Timer { id:themeSettle; interval:t.speed; onTriggered:win.switching=false }
    onNightChanged:{ switching=true; themeSettle.restart() }
    property string previousPeer
    Connections { target: chat
        ignoreUnknownSignals: true
        function onGroupSent(room, text, accepted) {
            if (accepted && win.inGroup && chat.peer === room && body.text === text) body.clear()
        }
        function onEndpoint(address, number, certificate, nickname) {
            prefsNet.address=address; prefsNet.number=number; prefsNet.mode="custom"; prefsNet.path=certificate; nick.text=nickname
        }
        function onChanged() {
            if (win.previousPeer!==chat.peer) {
                if(win.previousPeer){
                    details.close();memberDialog.close();historyDialog.close();lightbox.hide()
                    clearDialog.close();relation.close();groupConfirm.close();resendGroup.close()
                }
                win.previousPeer=chat.peer
                switcher.restart()
            }
            if (chat.accounts && chat.state==="online" && chat.profile.username && prefsNet.username!==chat.profile.username) {
                prefsNet.username=chat.profile.username
                prefsNet.sync()
            }
            if (chat.state === "offline") { body.clear(); lightbox.hide() }
            if (chat.state === "online" && win.page === "login") { win.signup=false; win.recovering=false; win.page="chat" }
        }
    }
    Sheet {
        id: groupForm; modal:true; anchors.centerIn:parent; width:Math.min(500,win.width-48)
        background:Rectangle { color:t.panel; radius:14; border.color:t.line }
        property string mode: "create"
        property var selected: []
        title: mode==="create" ? "创建群聊" : mode==="edit" ? "编辑群资料" : "邀请好友"
        header:DialogHeading { text:groupForm.title }
        standardButtons: Dialog.Ok | Dialog.Cancel
        onAboutToShow: {
            selected=[]
            groupName.text=mode==="edit" ? chat.group.name : ""
            groupAvatar.text=mode==="edit" ? chat.group.avatar : ""
        }
        onAccepted: {
            if (mode==="create") { chat.createGroup(groupName.text,groupAvatar.text,selected) }
            else if (mode==="edit") chat.groupAction("edit","",groupName.text,groupAvatar.text)
            else if (selected.length) chat.groupAction("invite",selected[0])
        }
        ColumnLayout {
            width: parent.width
            Field { id:groupName; visible:groupForm.mode!=="invite"; Layout.fillWidth:true; maximumLength:48; placeholderText:"群名称" }
            Field { id:groupAvatar; visible:groupForm.mode!=="invite"; Layout.fillWidth:true; maximumLength:8; placeholderText:"群头像字符（可选）" }
            Caption { visible:groupForm.mode!=="edit"; text:"请先通过安全号码核验要邀请的好友。" }
            ListView {
                Layout.fillWidth:true; Layout.preferredHeight:groupForm.mode==="edit" ? 0 : 180
                visible:groupForm.mode!=="edit"; clip:true
                model:chat.accounts ? chat.groupFriends : []
                delegate: CheckBox {
                    required property var modelData
                    width:ListView.view.width; text:modelData.name
                    checked:groupForm.selected.indexOf(modelData.account)>=0
                    onClicked: {
                        const rest=groupForm.selected.filter(id => id!==modelData.account)
                        groupForm.selected=checked ? (groupForm.mode==="invite" ? [modelData.account] : rest.concat(modelData.account)) : rest
                    }
                }
            }
        }
    }
    Sheet {
        id: memberDialog; objectName:"members"; modal:true; x:win.width-width; y:0; height:win.height; width:Math.min(500,win.width-24)
        background:Rectangle { color:t.panel; radius:14; border.color:t.line }
        title:"群成员和安全"; standardButtons:Dialog.Close
        header:DialogHeading { text:memberDialog.title }
        ColumnLayout {
            width:parent.width
                PhotoTools { account: "g/"+chat.peer }
                PhotoError {}
            Caption { Layout.fillWidth:true; wrapMode:Text.Wrap
                text:"群正文使用逐成员 Signal 会话。请分别核验设备安全号码。成员版本和摘要均经过签名验证。服务器仍知道群成员和投递状态。" }
                    Caption { visible:win.inGroup && !!chat.group.action; Layout.fillWidth:true; wrapMode:Text.Wrap
                        text:!visible ? "" : "群动态 · "+({"create":"群已创建","edit":"群资料已更新","invite":"已邀请新成员",
                            "accept":"有成员加入群聊","decline":"有邀请被拒绝","remove":"有成员被移除","leave":"有成员退出",
                            "promote":"已设置管理员","demote":"已撤销管理员","transfer":"群主已转让",
                            "replace":"已更新设备绑定","dissolve":"群已解散","cancel":"邀请已撤销"}[chat.group.action] || "") }
            Caption { text:win.inGroup ? "成员版本 "+chat.group.epoch : "" }
            ListView {
                Layout.fillWidth:true; Layout.preferredHeight:224; Layout.fillHeight:true; clip:true; spacing:6
                model:win.inGroup ? chat.group.members || [] : []
                delegate: RowLayout {
                    required property var modelData
                    width:ListView.view.width
                    Avatar { t:win.colors; key:"p/"+modelData.account; name:modelData.name || modelData.account; glyph:modelData.avatar || "" }
                    ColumnLayout { Layout.fillWidth:true
                        Label { Layout.fillWidth:true; elide:Text.ElideRight; textFormat:Text.PlainText; text:modelData.name || modelData.account }
                        Caption { text:({"owner":"群主","admin":"管理员","member":"成员"}[modelData.role])+" · "+
                                (modelData.trust==="verified" ? "设备已核验" : modelData.trust==="changed" ? "设备已变化" : "身份未核验") }
                    }
                    Action {
                        visible:modelData.account!==chat.profile.account
                        text:"安全号码"
                        onClicked:{ memberDialog.close(); chat.select(modelData.account); win.page="chat" }
                    }
                    ComboBox {
                        id: operation
                        visible:win.inGroup && chat.group.joined && modelData.account!==chat.profile.account &&
                                (chat.group.role==="owner" || (chat.group.role==="admin" && modelData.role==="member"))
                        model: !visible ? [] : chat.group.role==="owner" ? [
                            ["管理操作",""],["移除","remove"],["设为管理员","promote"],["撤销管理员","demote"],
                            ["转让群主","transfer"],["绑定已核验的新设备","replace"]] : [["管理操作",""],["移除","remove"]]
                        currentIndex:0
                        delegate: ItemDelegate { width:operation.width; text:modelData[0]; required property var modelData }
                        displayText:visible && currentIndex>=0 ? model[currentIndex][0] : ""
                        onActivated: index => {
                            if (index>0) {
                                groupConfirm.operation=model[index][1]
                                groupConfirm.target=modelData.account
                                groupConfirm.label=model[index][0]
                                groupConfirm.open()
                                currentIndex=0
                            }
                        }
                    }
                }
            }
            RowLayout {
                Action { text:"邀请"; visible:win.inGroup && chat.group.joined && chat.group.role!=="member"; onClicked:{groupForm.mode="invite"; groupForm.open()} }
                Action { text:"编辑群资料"; visible:win.inGroup && chat.group.joined && chat.group.role!=="member"; onClicked:{groupForm.mode="edit";groupForm.open()} }
                Icon { text:"搜索记录"; symbol:"search"; onClicked:{memberDialog.close();historyDialog.open()} }
                Action { text:"同步"; onClicked:chat.groupAction("sync") }
                Action { text:win.inGroup && chat.group.role==="owner" ? "解散群聊" : "退出群聊"
                    visible:win.inGroup && chat.group.joined
                    onClicked:{groupConfirm.operation=chat.group.role==="owner" ? "dissolve" : "leave";groupConfirm.target="";groupConfirm.label=text;groupConfirm.open()} }
            }
            RowLayout {
                Action { text:win.inGroup && chat.group.pinned ? "取消置顶" : "置顶"; onClicked:chat.settings(!chat.group.pinned,chat.group.muted) }
                Action { text:win.inGroup && chat.group.muted ? "取消静音" : "静音"; onClicked:chat.settings(chat.group.pinned,!chat.group.muted) }
                Action { text:"清除本地记录"; onClicked:clearDialog.open() }
            }
        }
    }
    Sheet {
        id: groupConfirm; modal:true; anchors.centerIn:parent; width:Math.min(400,win.width-48)
        background:Rectangle { color:t.panel; radius:14; border.color:t.line }
        property string operation
        property string target
        property string label
        title:label
        header:DialogHeading { text:groupConfirm.title }
        standardButtons:Dialog.Ok | Dialog.Cancel
        onAccepted:chat.groupAction(operation,target)
        Caption { text:"确认提交这项群成员变更？" }
    }
    Sheet {
        id: deliveryDialog; modal:true; anchors.centerIn:parent; width:Math.min(460,win.width-48)
        title:"逐成员消息状态"
        header:DialogHeading { text:deliveryDialog.title }
        background:Rectangle { color:t.panel; radius:14; border.color:t.line }
        footer: RowLayout {
            Item { Layout.fillWidth:true }
            Action { Layout.margins:12; text:"关闭"; onClicked:deliveryDialog.close() }
        }
        contentItem: ListView {
            implicitHeight:Math.min(260,Math.max(94,count*52)); spacing:8; clip:true
            model:win.inGroup ? chat.targetDetails : []
            delegate: RowLayout {
                required property var modelData
                width:ListView.view.width
                ColumnLayout { Layout.fillWidth:true
                    Label { text:modelData.name; textFormat:Text.PlainText; Layout.fillWidth:true; elide:Text.ElideRight }
                    Caption { text:modelData.state }
                }
                Action { text:"重试"; visible:modelData.progress===0 || modelData.progress===1; onClicked:chat.retryTarget(modelData.id) }
            }
        }
    }
    Sheet {
        id: resendGroup; modal:true; anchors.centerIn:parent; width:Math.min(420,win.width-48)
        property string message
        title:"向当前群成员新发"
        header:DialogHeading { text:resendGroup.title }
        background:Rectangle { color:t.panel; radius:14; border.color:t.line }
        standardButtons:Dialog.Ok | Dialog.Cancel
        onAccepted:chat.resend(message)
        Caption { width:parent.width; wrapMode:Text.Wrap; text:"这会创建一条新消息，当前成员都可能收到，包括后来加入的成员。旧消息的送达记录会保留。" }
    }
    Sheet {
        id:rotation; modal:true; anchors.centerIn:parent; width:Math.min(460,win.width-48)
        title:"接受联系人新身份"
        property string account
        onAboutToShow:account=chat.peer
        standardButtons:Dialog.Ok | Dialog.Cancel
        onAccepted:chat.replaceContact(account)
        Caption { width:parent.width; wrapMode:Text.Wrap
            text:"先通过独立渠道确认对方确实更换了设备。接受后将取消发送给旧身份的待发密文，需要重新比对安全号码。已有历史仍保留。" }
    }
    Sheet {
        id:historyDialog; modal:true; anchors.centerIn:parent; width:Math.min(520,win.width-48)
        title:"搜索本地记录"
        background:Rectangle { color:t.panel; radius:12; border.color:t.line }
        ColumnLayout {
            width:parent.width
            RowLayout {
                Layout.fillWidth:true
                Field { id:find; Layout.fillWidth:true; placeholderText:"正文关键词"; maximumLength:256; onAccepted:chat.searchHistory(text,false) }
                Action { text:"搜索"; onClicked:chat.searchHistory(find.text,false) }
            }
            ListView {
                Layout.fillWidth:true; Layout.preferredHeight:230; clip:true
                model: chat.accounts ? chat.matches : []
                delegate: Label { required property var modelData; width:ListView.view.width; padding:8
                    text:modelData.time+"  "+modelData.body; wrapMode:Text.Wrap; textFormat:Text.PlainText; color:t.ink }
            }
            RowLayout {
                Action { text:"继续搜索更早内容"; enabled:chat.accounts && chat.moreMatches; onClicked:chat.searchHistory(find.text,true) }
                Action { text:"关闭"; onClicked:historyDialog.close() }
            }
        }
    }
    Sheet {
        id:clearDialog; modal:true; anchors.centerIn:parent; width:Math.min(440,win.width-48)
        title:"删除本地聊天记录"
        standardButtons:Dialog.Ok | Dialog.Cancel
        onAccepted:chat.clearHistory()
        Caption { width:parent.width; wrapMode:Text.Wrap; text:"删除本设备的聊天记录。会话密钥和待发密文会保留。" }
    }
    Sheet {
        id:details; objectName:"contactDetails"; modal:true; x:win.width-width; y:0; height:win.height; width:Math.min(395,win.width-24)
        title:"联系人资料"
        property var person: ({})
        onAboutToShow: person=chat.contact
        background:Rectangle { color:t.panel; radius:12; border.color:t.line }
        ColumnLayout {
            width:parent.width; spacing:10
            Avatar { t:win.colors; Layout.alignment:Qt.AlignHCenter; Layout.preferredWidth:64; Layout.preferredHeight:64; key:details.person.account ? "p/"+details.person.account : ""; name:details.person.name || ""; glyph:details.person.avatar || "" }
            PhotoTools { account:details.person.account ? "p/"+details.person.account : "" }
            PhotoError {}
            Heading { Layout.fillWidth:true; horizontalAlignment:Text.AlignHCenter; elide:Text.ElideRight; text:details.person.name || "" }
            Caption { Layout.alignment:Qt.AlignHCenter; text:details.person.username ? "@"+details.person.username : "" }
            Caption { Layout.fillWidth:true; wrapMode:Text.Wrap; text:details.person.bio || "" }
            Caption { text:chat.accounts && chat.encrypted ? "TLS 1.3 · Signal 端到端加密" : "TLS 1.3" }
            Action { visible:chat.accounts && !!chat.number; text:"安全号码与二维码"; onClicked:{details.close();safety.open()} }
            Action { text:"搜索聊天记录"; onClicked:{details.close();historyDialog.open()} }
            Caption { text:chat.trust==="verified" ? "身份已核验" : chat.trust==="changed" ? "密钥已变化" : "身份未核验" }
            RowLayout {
                Action { palette.buttonText:t.dark?"#ffa7a4":"#a22929"; text:"移除好友"; onClicked:relation.ask("remove") }
                Action { palette.buttonText:t.dark?"#ffa7a4":"#a22929"; text:"加入黑名单"; onClicked:relation.ask("block") }
                Action { text:"关闭"; onClicked:details.close() }
            }
            RowLayout {
                Action { text:chat.accounts && chat.contact.pinned ? "取消置顶" : "置顶"; onClicked:chat.settings(!chat.contact.pinned,chat.contact.muted) }
                Action { text:chat.accounts && chat.contact.muted ? "取消静音" : "静音"; onClicked:chat.settings(chat.contact.pinned,!chat.contact.muted) }
                Action { text:"清空本地记录"; onClicked:{ details.close(); clearDialog.open() } }
            }
        }
    }
    Sheet {
        id:profileDialog; modal:true; anchors.centerIn:parent; width:Math.min(440,win.width-48)
        title:"个人资料"
        onAboutToShow:{ display.text=chat.profile.name || ""; glyph.text=chat.profile.avatar || ""; bio.text=chat.profile.bio || "" }
        background:Rectangle { color:t.panel; radius:12; border.color:t.line }
        ColumnLayout {
            width:parent.width
            Avatar { t:win.colors; Layout.alignment:Qt.AlignHCenter; implicitWidth:64
                key:chat.accounts && chat.profile.account ? "p/"+chat.profile.account : ""; name:display.text; glyph:glyph.text }
            PhotoTools { account:chat.accounts && chat.profile.account ? "p/"+chat.profile.account : "" }
            PhotoError {}
            Caption { text:chat.accounts && chat.profile.username ? "@"+chat.profile.username : "" }
            Field { id:display; Layout.fillWidth:true; placeholderText:"显示昵称"; maximumLength:24 }
            Field { id:glyph; Layout.fillWidth:true; placeholderText:"头像符号，例如 🌿"; maximumLength:6 }
            Field { id:bio; Layout.fillWidth:true; placeholderText:"个人简介"; maximumLength:192 }
            Action { text:"保存"; onClicked:{ chat.edit(display.text,glyph.text,bio.text); profileDialog.close() } }
        }
    }
    Sheet {
        id: passwordDialog; modal:true; anchors.centerIn:parent; width:Math.min(420,win.width-48)
        title:"修改密码"
        onClosed:{ oldPassword.clear(); newPassword.clear() }
        background:Rectangle { color:t.panel; radius:12; border.color:t.line }
        ColumnLayout {
            width:parent.width
            Field { id:oldPassword; Layout.fillWidth:true; echoMode:TextInput.Password; placeholderText:"当前密码" }
            Field { id:newPassword; Layout.fillWidth:true; echoMode:TextInput.Password; placeholderText:"新密码" }
            Action { text:"保存"; enabled:!!oldPassword.text && !!newPassword.text
                onClicked:{ chat.changePassword(oldPassword.text,newPassword.text); passwordDialog.close() } }
        }
    }
    Sheet {
        id:lockForm; anchors.centerIn:parent; modal:true; width:Math.min(440,win.width-48)
        header:DialogHeading { text:"本机应用锁" }
        background:Rectangle { color:t.panel; border.color:t.line; radius:14 }
        onAboutToShow:duration.currentIndex=[0,1,5,15,30].indexOf(win.gate.minutes)
        onClosed:{ previous.clear(); secret.clear(); repeat.clear() }
        ColumnLayout {
            width:parent.width; spacing:12
            Caption { Layout.fillWidth:true; wrapMode:Text.Wrap; text:"与账号密码分开设置。锁定会中断传输并退出聊天，解锁后需要重新登录。忘记口令无法在本机找回，请事先保管好账号恢复码。" }
            Field { id:previous; visible:!!win.gate && win.gate.enabled; Layout.fillWidth:true; echoMode:TextInput.Password; placeholderText:"原应用锁口令" }
            Field { id:secret; Layout.fillWidth:true; echoMode:TextInput.Password; placeholderText:"新应用锁口令，至少 8 个字符" }
            Field { id:repeat; Layout.fillWidth:true; echoMode:TextInput.Password; placeholderText:"再次输入新口令" }
            ComboBox { id:duration; Layout.fillWidth:true; model:["关闭空闲锁定","空闲 1 分钟","空闲 5 分钟","空闲 15 分钟","空闲 30 分钟"] }
            Caption { text:repeat.text!==secret.text ? "两次输入不一致" : win.gate ? win.gate.warning : "" }
            RowLayout {
                Action { text:"保存"; enabled:secret.text.length>=8 && secret.text===repeat.text
                    onClicked:if (win.gate.configure(previous.text,secret.text,[0,1,5,15,30][duration.currentIndex],false)) lockForm.close() }
                Action { text:"关闭应用锁"; visible:previous.visible; onClicked:if (win.gate.configure(previous.text,"",0,true)) lockForm.close() }
                Action { text:"取消"; onClicked:lockForm.close() }
            }
        }
    }
    Native.FileDialog {
        id:scanFile
        title:"导入独立渠道取得的对方二维码"
        nameFilters:["图片 (*.png *.jpg *.jpeg)"]
        onAccepted:if (win.openSession) chat.compare(safety.account,safety.digits,selectedFile,channel.checked && safety.visible)
    }
    Connections {
        target:chat
        ignoreUnknownSignals:true
        function onCodeReady(account,digits,image) {
            if (account===safety.account && digits===safety.digits) safety.picture=image
        }
        function onCompared(account,digits,matched) {
            if (account===safety.account && digits===safety.digits)
                safety.report=matched ? "核验成功，已保存当前设备身份" : "核验失败，请重新确认联系人和图片来源"
        }
    }
    Sheet {
        id:safety; objectName:"safetyDialog"; modal:true; anchors.centerIn:parent; width:Math.min(440,win.width-48)
        property string digits: ""
        property string account: ""
        property string picture:""
        property string report:""
        readonly property bool current:!!digits && chat.number===digits && chat.peer===account && chat.state==="online"
        onAboutToShow: {
            digits=chat.number; account=chat.peer; picture=""; report=""; channel.checked=false
            if (current) chat.fingerprint(account,digits)
        }
        background:Rectangle { color:t.panel; radius:12; border.color:t.line }
        header:Label { padding:16; color:t.ink; font.bold:true; font.pixelSize:19; text:"核验联系人身份" }
        footer:Item { implicitHeight:50; Action { anchors.right:parent.right; anchors.rightMargin:14; text:"关闭"; onClicked:safety.close() } }
        ColumnLayout {
            width:parent.width
            Caption { text:"账号  " + safety.account; wrapMode:Text.WrapAnywhere; Layout.fillWidth:true }
            Image {
                visible:safety.current && !!safety.picture
                Layout.alignment:Qt.AlignHCenter
                Layout.preferredWidth:Math.min(192,win.height-405)
                Layout.preferredHeight:Layout.preferredWidth
                source:safety.current ? safety.picture : ""; cache:false; smooth:false
            }
            Caption { text:"当面核对，或通过独立可信渠道交换二维码。"; wrapMode:Text.Wrap }
            Label { Layout.fillWidth:true; wrapMode:Text.Wrap; font.pixelSize:20; color:t.ink; text:safety.digits ? safety.digits.match(/.{1,5}/g).join("  ") : "" }
            RowLayout {
                CheckBox { id:channel; text:"图片来自独立可信渠道" }
                Action { text:"导入核验"; enabled:channel.checked && safety.current; onClicked:scanFile.open() }
            }
            Caption { color:safety.current && safety.report.startsWith("核验成功") ? t.accent : t.dark ? "#ffb59c" : "#a33220"; visible:!safety.current || !!safety.report; text:safety.current ? safety.report : "身份或连接已变化，请重新核验" }
            Action { text:"我已逐组核对，一致"; enabled:chat.secure && !!safety.digits && chat.number===safety.digits && chat.peer===safety.account; onClicked:{chat.verify(safety.digits); safety.close()} }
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
                Image {
                    Layout.alignment:Qt.AlignHCenter
                    Layout.topMargin:16
                    Layout.bottomMargin:18
                    Layout.preferredWidth:36
                    Layout.preferredHeight:36
                    source:"qrc:/brand.png"
                    mipmap:true
                }
                Destination { page:"chat"; symbol:"message-circle"; text:"会话" }
                Destination { page:"contacts"; symbol:"users"; text:"好友"; visible:chat.accounts }
                Item { Layout.fillHeight:true }
                Icon {
                    Layout.alignment: Qt.AlignHCenter
                    implicitWidth: win.compact ? 38 : 42
                    visible: !!win.gate && win.gate.enabled
                    rail: true
                    symbol: "lock-keyhole"; text: "立即锁定  Ctrl+L"
                    onClicked:win.gate.lock()
                }
                Destination { page:"servers"; symbol:"server"; text:"服务器" }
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
                    Heading { text:"会话"; Layout.fillWidth:true; font.pixelSize:22 }
                    Icon { symbol:"square-pen"; visible:chat.accounts && chat.groupsReady; text:"新建群聊"; onClicked:{ groupForm.mode="create"; groupForm.open() } }
                }
                Field {
                    id:searchBox
                    objectName:"filter"
                    visible:chat.accounts
                    Layout.fillWidth:true
                    Layout.leftMargin:12; Layout.rightMargin:12; Layout.bottomMargin:10
                    implicitHeight:36
                    leftPadding:36; rightPadding:32
                    font.pixelSize:t.caption
                    placeholderText:"搜索联系人和群聊"
                    onTextEdited:chat.filter(text)
                    Glyph { x:11; anchors.verticalCenter:parent.verticalCenter; width:17; height:17; symbol:"search"; tint:searchBox.activeFocus?t.accent:t.muted }
                    Icon {
                        anchors.right:parent.right; anchors.verticalCenter:parent.verticalCenter
                        visible:searchBox.length>0
                        symbol:"x"; size:16; implicitWidth:32; text:"清除搜索"
                        onClicked:{ searchBox.clear(); chat.filter(""); searchBox.forceActiveFocus() }
                    }
                }
                ListView {
                    id:inbox
                    Layout.fillWidth:true; Layout.fillHeight:true; clip:true; spacing:0
                    boundsBehavior:Flickable.StopAtBounds
                    Caption { visible:inbox.count===0; anchors.horizontalCenter:parent.horizontalCenter; y:42
                        text:searchBox.text ? "没有匹配的会话" : "暂无会话" }
                    model:chat.accounts ? chat.conversations : chat.people
                    delegate: ItemDelegate {
                        id:tile; objectName:"conversationRow"
                        readonly property bool manageable:chat.accounts && (!entry.group || !!entry.joined)
                        Keys.onMenuPressed: options.popup()
                        Keys.onPressed:event=>{if(event.key===Qt.Key_F10 && event.modifiers & Qt.ShiftModifier){options.popup();event.accepted=true}}
                        ContextMenu.menu:PopupList {
                            id:options
                            objectName:"conversationMenu"
                            Choice { symbol:"message-circle"; text:"打开会话"; onTriggered:tile.clicked() }
                            Choice { symbol:"user-round"; visible:chat.accounts; text:entry.group?"群成员与安全":"联系人资料"; onTriggered:{ tile.clicked(); Qt.callLater(win.showInfo) } }
                            Choice { symbol:"pin"; visible:tile.manageable; text:entry.pinned?"取消置顶":"置顶"; onTriggered:chat.configure(entry.key,!entry.pinned,!!entry.muted) }
                            Choice { symbol:"bell-off"; visible:tile.manageable; text:entry.muted?"取消静音":"静音"; onTriggered:chat.configure(entry.key,!!entry.pinned,!entry.muted) }
                        }
                        required property var entry
                        readonly property bool selected:chat.accounts ? !!entry.selected : chat.peer===entry.name
                        readonly property bool reveal:hovered || visualFocus || more.activeFocus
                        readonly property int diameter:win.compact ? 40 : t.face
                        width:ListView.view.width
                        height:win.compact ? 62 : t.row
                        leftPadding:win.compact ? 10 : 14
                        rightPadding:win.compact ? 10 : 14
                        verticalPadding:6
                        Accessible.name:entry.name+(entry.unread>0 ? "，"+entry.unread+" 条未读" : "")
                        background:Rectangle {
                            id:surface
                            color:tile.selected ? t.wash : tile.down ? t.pressed : tile.hovered || tile.visualFocus ? t.over : t.panel
                            border.color:tile.visualFocus ? t.accent : "transparent"
                            Behavior on color { ColorAnimation { duration:t.select; easing.type:t.curve } }
                            Rectangle { width:3; height:32; radius:1; anchors.verticalCenter:parent.verticalCenter; color:t.accent; visible:tile.selected }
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
                                    Glyph {
                                        visible:!!entry.mark; Layout.preferredWidth:16; Layout.preferredHeight:16
                                        symbol:entry.mark==="saved" ? "tick" : entry.mark==="read" || entry.mark==="double" ? "ticks" : "alert"
                                        tint:entry.mark==="read" ? t.read : symbol==="alert" ? t.warning : t.muted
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
                                    Caption {
                                        Layout.fillWidth:true; elide:Text.ElideRight; maximumLineCount:1
                                        font.pixelSize:t.caption
                                        text:entry.invited ? "入群邀请" : entry.preview ||
                                             (entry.group ? (entry.joined ? (entry.members||[]).length+" 位成员" : "历史群聊") : entry.online ? "在线" : "离线")
                                    }
                                    Glyph { visible:!!entry.muted && !tile.reveal; symbol:"bell-off"; tint:t.muted; Layout.preferredWidth:14; Layout.preferredHeight:14 }
                                    Glyph { visible:!!entry.pinned && !tile.reveal; symbol:"pin"; tint:t.muted; Layout.preferredWidth:14; Layout.preferredHeight:14 }
                                    Item {
                                        visible:tile.reveal
                                        implicitWidth:21; implicitHeight:18
                                        Icon {
                                            id:more; anchors.centerIn:parent; implicitWidth:24
                                            symbol:"ellipsis"; text:"会话操作"; size:17
                                            onClicked:options.popup()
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
                        onClicked:{
                            if (entry.selected) return
                            body.clear()
                            if (entry.group) chat.selectGroup(entry.room)
                            else chat.select(entry.account || entry.name)
                            body.forceActiveFocus()
                        }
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
            currentIndex: win.page === "settings" ? 2 : win.page === "servers" || chat.state !== "online" ? 0 : win.page==="contacts" ? 3 : 1
            Item {
                ScrollView {
                    anchors.fill:parent; contentWidth:availableWidth; clip:true
                    ColumnLayout {
                        width:Math.min(390,parent.width-48); x:(parent.width-width)/2; y:Math.max(14,(pages.height-implicitHeight)/2); spacing:7
                        Image { Layout.preferredWidth:48; Layout.preferredHeight:48; source:"qrc:/brand.png"; mipmap:true }
                        Heading { text:win.page === "servers" ? "服务器管理" : win.recovering ? "更换账号设备" : win.signup ? "注册 CipherChat" : "登录 CipherChat" }
                        Caption { visible:chat.state!=="offline"; text:chat.state==="online" ? "已连接 · TLS 1.3" : "正在验证并登录…" }
                        Label { visible:!chat.accounts || win.signup; text:chat.accounts ? "显示昵称" : "临时昵称" }
                        Field { id:nick; objectName:"nickname"; visible:!chat.accounts || win.signup; Layout.fillWidth:true; placeholderText:"输入昵称"; enabled:host.enabled; onAccepted:join.clicked() }
                        Label { visible:chat.accounts; text:"用户名" }
                        Field { id:user; objectName:"username"; text:prefsNet.username; visible:chat.accounts; Layout.fillWidth:true; placeholderText:"3–24 位英文字母、数字或下划线"; enabled:host.enabled }
                        Label { visible:chat.accounts; text:"密码" }
                        Field { id:password; objectName:"password"; visible:chat.accounts; Layout.fillWidth:true; echoMode:TextInput.Password; enabled:host.enabled; onAccepted:join.clicked() }
                        Caption { visible:win.recovering; Layout.fillWidth:true; wrapMode:Text.Wrap
                            text:"在新的本机资料目录操作。向服务管理员领取一次性恢复码。旧会话、离线队列和信任状态不会转入新设备。" }
                        Field { id:recovery; visible:win.recovering; Layout.fillWidth:true; echoMode:TextInput.Password; enabled:host.enabled; placeholderText:"一次性恢复码" }
                        Label {
                            text: ({
                                connection_timeout:"连接超时，请核对服务器地址、端口和服务是否已启动。",
                                duplicate_name:"该昵称已被使用，请换一个昵称。", invalid_ca:"无法读取 CA 证书，请检查路径。",
                                invalid_credentials:"用户名或密码错误。", invalid_registration:"注册资料格式不正确。",
                                registration_unavailable:"用户名或当前设备已绑定，或服务器账号容量已满。",
                                account_device_conflict:"这个账号绑定了其他设备。请使用原资料目录，身份不会自动替换。",
                                identity_conflict:"设备在线或身份绑定冲突。", login_rate_limited:"请求过多，请稍后再试。",
                                invalid_recovery:"密码或恢复码错误，或恢复码已过期。", recovery_storage:"设备更换失败，服务器记录未替换。",
                                recovery_requires_fresh_profile:"请选择一个从未登录过的本机资料目录。",
                                password_changed:"密码已修改，设备身份保持不变。", invalid_password:"新密码长度不合要求。"
                            })[chat.notice] || chat.notice
                            visible:text.length>0; Layout.fillWidth:true; wrapMode:Text.Wrap; textFormat:Text.PlainText; color:t.dark ? "#ffaea3" : "#923824"
                        }
                        Action {
                            id:join; objectName:"join"; primary:true; Layout.fillWidth:true; Layout.preferredHeight:42; Layout.topMargin:8
                            text:chat.state === "online" ? "退出登录" : chat.state === "connecting" ? "取消连接" : win.recovering ? "确认更换设备" : win.signup ? "注册并登录" : "登录"
                            onClicked: {
                                if (chat.state !== "offline") { chat.logout(); return }
                                if (!win.certificate) { win.advanced(); return }
                                win.page="login"
                                if (chat.accounts) {
                                    if (win.recovering) chat.recoverAccount(prefsNet.address,prefsNet.number,win.certificate,user.text,password.text,recovery.text)
                                    else chat.loginAccount(prefsNet.address,prefsNet.number,win.certificate,nick.text,user.text,password.text,win.signup)
                                    password.clear(); recovery.clear()
                                } else chat.login(prefsNet.address,prefsNet.number,win.certificate,nick.text)
                            }
                        }
                        RowLayout { Layout.fillWidth:true
                        Action { visible:chat.accounts && host.enabled && !win.recovering; text:win.signup ? "已有账号，返回登录" : "创建账号"
                            onClicked:{ win.signup=!win.signup; win.page="login"; password.clear() } }
                        Action { visible:win.recovering; text:"返回登录"; onClicked:{win.recovering=false;password.clear();recovery.clear()} }
                        Item { Layout.fillWidth:true }
                        Action { visible:host.enabled; text:"高级连接设置"; onClicked:win.advanced() }
                        }
                        Action { visible:chat.accounts && chat.state==="online"; text:"修改密码"; onClicked:passwordDialog.open() }
                        Caption { visible:!chat.accounts || win.signup || chat.state==="online"; text:chat.secure ? "此设备使用独立身份。首次聊天时请确认联系人的安全号码。" : "TLS 测试连接，服务器可读取正文。"; wrapMode:Text.Wrap; Layout.fillWidth:true }
                    }
                }
            }
            ColumnLayout {
                spacing:0
                Rectangle {
                    color:t.panel
                    Layout.fillWidth:true
                    implicitHeight:t.bar
                    Rectangle { anchors.bottom:parent.bottom; width:parent.width; height:1; color:t.line }
                    RowLayout {
                        anchors.fill:parent; anchors.leftMargin:win.inset-8; anchors.rightMargin:win.inset-4; spacing:4
                    ItemDelegate {
                        Layout.fillWidth:true; enabled:chat.accounts && !!chat.peer
                        background:Rectangle { color:parent.hovered || parent.visualFocus ? t.over : "transparent"; radius:t.corner
                            Behavior on color { ColorAnimation { duration:t.hover; easing.type:t.curve } } }
                        contentItem:RowLayout {
                            spacing:12
                                GroupAvatar { t:win.colors; visible:win.inGroup; faces:win.inGroup ? chat.group.faces || [] : []
                                    key:win.inGroup ? "g/"+chat.peer : ""; name:chat.secure ? chat.title : ""; glyph:win.inGroup ? chat.group.avatar || "" : "" }
                                Avatar { t:win.colors; visible:!!chat.peer && !win.inGroup; name:chat.secure ? chat.title : chat.peer
                                    key:chat.accounts ? "p/"+chat.peer : chat.peer; online:chat.accounts && !!chat.contact.online
                                    glyph:chat.accounts ? chat.contact.avatar || "" : "" }
                            ColumnLayout {
                                Layout.fillWidth:true; spacing:3
                                Heading { Layout.fillWidth:true; elide:Text.ElideRight; font.pixelSize:16; text:(chat.secure ? chat.title : chat.peer) || "CipherChat" }
                                Caption { Layout.fillWidth:true; elide:Text.ElideRight
                                    text:!chat.accounts || !chat.peer ? "TLS 1.3 · 服务器证书已验证" : win.inGroup ?
                                        (chat.group.members||[]).length+" 位成员" :
                                        (chat.contact.online?"在线":"离线") + "  ·  "+(chat.encrypted?"Signal 端到端加密":"TLS 1.3") }
                            }
                        }
                        onClicked:win.showInfo()
                    }
                    Icon {
                        objectName:"downToLatest"
                        enabled:!stream.atYEnd && stream.count>0 && stream.contentHeight>stream.height
                        visible:opacity>0; opacity:enabled ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration:t.select; easing.type:t.curve } }
                        symbol:"down"; tint:t.accent; text:"回到最新"
                        onClicked:{ stream.follow=true; stream.positionViewAtEnd() }
                    }
                    Icon { symbol:"search"; text:"搜索记录"; visible:chat.accounts && !!chat.peer && (!win.inGroup || !chat.group.invited); onClicked:historyDialog.open() }
                    Icon { symbol:"ellipsis"; objectName:"openDetails"; text:"会话详情"; visible:chat.accounts && !!chat.peer; onClicked:win.showInfo() }
                    }
                }
                ColumnLayout {
                    visible:chat.secure && !!chat.peer && !win.inGroup && ["new","changed"].includes(chat.trust)
                    Layout.fillWidth:true; Layout.leftMargin:20; Layout.rightMargin:20
                    Caption { color:chat.secure && chat.trust==="changed" ? (t.dark ? "#ffaea3" : "#923824") : t.muted; text:!chat.secure ? "" : chat.trust === "changed" ? "警告：联系人身份已变化，发送已停止。" : chat.trust === "new" ? "首次联系，请确认是否信任此设备。" : (chat.encrypted ? "Signal 端到端加密" : "等待建立 Signal 会话") + " · " + (chat.trust === "verified" ? "身份已核验" : "身份未核验") }
                    Caption { visible:chat.secure && chat.trust==="new"; text:"设备所属账号  " + chat.peer }
                    RowLayout {
                        Action { visible:chat.secure && chat.trust==="new"; text:"接受首次身份"; onClicked:chat.accept() }
                        Action { visible:chat.secure && !!chat.number; text:"查看安全号码"; onClicked:safety.open() }
                        Action { visible:chat.accounts && chat.trust==="changed"; text:"核对并接受新设备"; onClicked:rotation.open() }
                    }
                    Caption { visible:!!chat.notice; text:chat.notice; wrapMode:Text.Wrap }
                }
                ColumnLayout {
                    visible:win.inGroup && (!chat.group.canSend || (!!chat.notice && chat.notice!=="contact_updated"))
                    Layout.fillWidth:true; Layout.leftMargin:20; Layout.rightMargin:20; Layout.topMargin:8
                    Caption { visible:win.inGroup && !chat.group.invited && !chat.group.canSend; Layout.fillWidth:true; wrapMode:Text.Wrap
                        text:!win.inGroup ? "" : chat.group.invited ? "你收到一条已签名的入群邀请" :
                             chat.group.dissolved ? "此群已解散，保留已收到的本地历史" :
                             !chat.group.joined ? "你已离开此群" : chat.group.canSend ?
                             "成员已核验 · 发出时分别用 Signal 加密 · 版本 "+chat.group.epoch :
                             "暂不能发送 · 请核验每位成员的设备身份" }
                    Caption { visible:!!chat.notice && chat.notice!=="contact_updated"; Layout.fillWidth:true; wrapMode:Text.Wrap
                        text:({"group_identity_unverified":"请先核验该好友的安全号码。",
                                "group_identity_or_history_conflict":"群成员签名、历史版本或设备身份无法核验。",
                                "group_epoch_mismatch":"成员版本已变化，旧版本的新增投递已停止。",
                                "group_rate_limited":"群成员变更较快，请等当前变更完成。",
                                "group_unavailable":"群组尚未就绪，请先完成同步。",
                                "no_prekey":"目标设备的预密钥暂不可用，可稍后重试。",
                                "group_queue_full":"本机有太多待确认的群消息。输入内容已保留，请等部分消息送达后重试。",
                                "queue_full":"服务器队列已满。恢复投递后，可在送达详情中重试该成员的原密文。",
                                "spool_storage":"服务器暂未保存这份密文，可以重试。" }[chat.notice] || chat.notice) }
                }
                Item {
                    Layout.fillWidth:true; Layout.fillHeight:true; Layout.minimumHeight:70
                    Caption { anchors.centerIn:parent; visible:!chat.peer; text:"选择一个会话开始聊天" }
                    Rectangle {
                        z:1; anchors.centerIn:parent; width:Math.min(parent.width-32,400); height:invite.implicitHeight+40
                        visible:win.inGroup && !!chat.group.invited
                        color:t.panel; border.color:t.line; radius:14
                        ColumnLayout {
                            id:invite; anchors.left:parent.left; anchors.right:parent.right; anchors.top:parent.top; anchors.margins:20
                            Heading { Layout.fillWidth:true; text:"入群邀请" }
                            Caption { Layout.fillWidth:true; wrapMode:Text.Wrap; text:"加入后可收取发给当前设备的群消息。请在发送前核验其他成员。" }
                            RowLayout {
                                Action { text:"接受邀请"; onClicked:chat.groupAction("accept") }
                                Action { text:"拒绝"; onClicked:chat.groupAction("decline") }
                            }
                        }
                    }
                    ListView {
                        id:stream; reuseItems:true; boundsBehavior:Flickable.StopAtBounds; objectName:"conversationMessages"
                        anchors.fill:parent
                        anchors.leftMargin:Math.max(win.inset,(parent.width-1040)/2)
                        anchors.rightMargin:anchors.leftMargin
                        anchors.topMargin:4; anchors.bottomMargin:8
                        spacing:0; clip:true
                        ScrollBar.vertical:ScrollBar { width:6; policy:ScrollBar.AsNeeded }
                        model:chat.messages
                        NumberAnimation { id:switcher; target:stream; property:"opacity"; from:0.8; to:1; duration:motion.appear; easing.type:t.curve }
                        function settle(){ if(follow){forceLayout(); if(contentHeight<=height) positionViewAtBeginning(); else positionViewAtEnd()} }
                        onContentHeightChanged:Qt.callLater(settle)
                        onHeightChanged:Qt.callLater(settle)
                        onWidthChanged:Qt.callLater(settle)
                        property bool follow:true
                        onContentYChanged:if(moving || dragging || flicking) follow=atYEnd
                        property string conversation:chat.peer
                        onConversationChanged:{follow=true; Qt.callLater(settle)}
                        onMovementEnded:follow=atYEnd
                        onCountChanged:if(follow) Qt.callLater(settle)
                        header:Item {
                            width:stream.width; height:chat.accounts && chat.older ? 38 : 0; visible:height>0
                            Action { anchors.centerIn:parent; text:"加载更早记录"; onClicked:{stream.follow=false;chat.olderHistory()} }
                        }
                        Connections {
                            target:chat.messages
                            property string anchorId:""
                            property real offset
                            function onModelAboutToBeReset(){
                                anchorId=""
                                if(stream.follow)return
                                const item=stream.itemAt(10,stream.contentY+2)
                                if(item){ anchorId=item.entry.id||""; offset=item.y-stream.contentY }
                            }
                            function onModelReset(){
                                const id=anchorId,top=offset
                                Qt.callLater(function(){
                                    if(stream.follow){stream.settle();return}
                                    if(!id)return
                                    for(let i=0;i<stream.count;i++){
                                        const row=stream.model.data(stream.model.index(i,0),256)
                                        if(row && row.id===id){
                                            stream.positionViewAtIndex(i,ListView.Beginning)
                                            const item=stream.itemAtIndex(i)
                                            if(item)stream.contentY=item.y-top
                                            break
                                        }
                                    }
                                })
                            }
                        }
                        delegate: Item {
                            required property var entry
                            id:line; objectName:"messageRow"
                            required property int index
                            readonly property bool member:win.inGroup && !entry.mine
                            readonly property int gap:entry.joinedAbove ? 3 : 10
                            width:stream.width; height:bubble.y+bubble.height
                            transform:Translate { id:lift }
                            ParallelAnimation {
                                id:arrival
                                NumberAnimation { target:line; property:"opacity"; from:0.22; to:1; duration:t.appear; easing.type:t.curve }
                                NumberAnimation { target:lift; property:"y"; from:9; to:0; duration:t.appear; easing.type:t.curve }
                            }
                            ListView.onAdd:if (stream.follow && win.visible && win.visibility!==Window.Minimized &&
                                win.openSession && win.page==="chat" && !t.reduced) arrival.restart()
                            ListView.onPooled:{
                                arrival.stop(); opacity=1; lift.y=0
                                bubble.editor.deselect()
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
                            Keys.onMenuPressed:actions.popup()
                            Keys.onPressed:event=>{if(event.key===Qt.Key_F10 && event.modifiers & Qt.ShiftModifier){actions.popup();event.accepted=true}}
                            HoverHandler { id:over }
                            Icon {
                                symbol:"ellipsis"; text:"消息操作"; objectName:"messageMore"
                                x:entry.mine ? bubble.x-width : bubble.x+bubble.width
                                y:bubble.y; visible:over.hovered || line.activeFocus || activeFocus
                                onClicked:actions.popup()
                            }
                            Bubble {
                                id:bubble
                                t:win.colors; note:entry; group:win.inGroup; accounts:chat.accounts
                                y:labels.height+line.gap
                                x:entry.mine ? parent.width-width : line.member ? 42 : 0
                                limit:Math.min(576,parent.width*0.78,parent.width-(line.member ? 82 : 40))
                                quote:chat.accounts && entry.reply ? chat.reference(entry.reply) : ""
                                onDelivery:win.showDelivery(entry.id)
                                onPreview:lightbox.showImage(entry)
                                border.color:line.visualFocus ? t.accent : "transparent"
                                ContextMenu.menu: PopupList {
                                    id:actions; objectName:"messageMenu"
                                    Choice { symbol:"reply"; text:"回复"; visible:chat.accounts && !!entry.id && (!win.inGroup || !!chat.group.joined)
                                        onTriggered:{chat.quoteMessage(entry.id,entry.body);body.forceActiveFocus()} }
                                    Choice { symbol:"copy"; objectName:"copyMessage"; text:bubble.editor.selectedText?"复制选中内容":entry.file?"复制文件名":"复制"
                                        onTriggered:{if(!bubble.editor.selectedText)bubble.editor.selectAll();bubble.editor.copy();bubble.editor.deselect()} }
                                    Choice { symbol:"folder"; text:"另存为"; visible:chat.accounts && !!entry.file && chat.attachments && !chat.fileBusy && !chat.fileRetry
                                        onTriggered:attachmentExport.suggest(entry) }
                                    Choice { symbol:"send"; visible:chat.secure && !!entry.retry; text:"重试密文"; onTriggered:chat.retry(entry.id) }
                                    Choice { symbol:"send"; visible:chat.accounts && !!entry.resend; text:win.inGroup?"作为新消息发出":"重新发送"
                                        onTriggered:{if(win.inGroup){resendGroup.message=entry.id;resendGroup.open()}else chat.resend(entry.id)} }
                                    Choice { symbol:"shield-check"; visible:win.inGroup && !!entry.mine; text:"送达详情"; onTriggered:win.showDelivery(entry.id) }
                                }
                            }
                        }
                    }
                }
                Action { visible:!!win.dropError; text:win.dropError+"   ×"; onClicked:win.dropError="" }
                RowLayout {
                    visible:chat.accounts && !!chat.fileStatus; Layout.fillWidth:true; Layout.leftMargin:16
                    ProgressBar { visible:chat.accounts && chat.fileBusy; Layout.preferredWidth:84
                        indeterminate:chat.accounts && chat.fraction<0
                        value:chat.accounts ? Math.max(0,chat.fraction) : 0
                        Behavior on value { NumberAnimation { duration:motion.press; easing.type:t.curve } }
                    }
                    Caption { Layout.fillWidth:true; text:visible ? chat.fileStatus : ""; wrapMode:Text.Wrap }
                    Action { visible:chat.accounts && chat.fileRetry; enabled:chat.attachments; text:"重试传输"; onClicked:chat.retryFile() }
                    Action { visible:chat.accounts && (chat.fileBusy || chat.fileRetry); text:"取消传输"; onClicked:chat.cancelFile() }
                }
                Rectangle {
                    visible:!!chat.peer && (!win.inGroup || !!chat.group.joined)
                    Layout.fillWidth:true; Layout.margins:Math.max(win.inset,(pages.width-1040)/2); Layout.topMargin:4; Layout.bottomMargin:16
                    id:inputBar
                    objectName:"inputBar"
                    implicitHeight:compose.height+14+replying.height
                    color:t.panel; radius:16
                    border.color:body.activeFocus ? Qt.alpha(t.accent,0.8) : t.line
                    Behavior on border.color { ColorAnimation { duration:t.hover; easing.type:t.curve } }
                    RowLayout {
                        id:replying; visible:chat.accounts && !!chat.quote
                        x:14; y:4; width:parent.width-22; height:visible ? 42 : 0; spacing:10
                        Rectangle { implicitWidth:3; implicitHeight:24; radius:2; color:t.accent }
                        Glyph { symbol:"reply"; tint:t.accent; implicitWidth:17; implicitHeight:17 }
                        Caption {
                            Layout.fillWidth:true; elide:Text.ElideRight; maximumLineCount:1; font.pixelSize:t.caption
                            text:replying.visible ? chat.quote.replace(/[\r\n]+/g," ") : ""
                        }
                        Icon { symbol:"x"; text:"取消回复"; size:17; onClicked:{ chat.quoteMessage("",""); body.forceActiveFocus() } }
                    }
                    RowLayout {
                        id:compose; width:parent.width-16; x:8; y:7+replying.height; spacing:5
                    Icon { symbol:"paperclip"; visible:chat.accounts && chat.attachments; text:"附件"; objectName:"attachmentPicker"
                        Layout.alignment:Qt.AlignBottom
                        enabled:win.canAttach && !chat.fileBusy && !chat.fileRetry; onClicked:{ attachmentPicker.target=chat.destination(); attachmentPicker.open() } }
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
                            font.pixelSize:t.message; textFormat:TextEdit.PlainText
                            selectionColor:t.accent; selectedTextColor:t.solidText; placeholderTextColor:t.muted
                            background:null; placeholderText:"写消息…"; wrapMode:TextEdit.Wrap
                            Keys.onPressed: event => {
                                if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && !(event.modifiers & Qt.ShiftModifier) && !inputMethodComposing) {
                                    event.accepted=true; if (send.enabled) send.clicked()
                                }
                            }
                        }
                    }
                    Icon { symbol:"send"; primary:enabled; id:send; objectName:"sendMessage"; text:"发送"
                        Layout.alignment:Qt.AlignBottom; implicitWidth:38; implicitHeight:38; opacity:enabled ? 1 : 0.52
                        Behavior on opacity { NumberAnimation { duration:t.hover; easing.type:t.curve } }
                        enabled:!!body.text.trim() && chat.state==="online" && (win.inGroup ? !!chat.group.canSend : !chat.secure || chat.trust==="verified" || chat.trust==="unverified")
                        onClicked:{ if (chat.send(body.text) !== false) body.clear(); body.forceActiveFocus() } }
                    }
                }
            }
            ScrollView {
                clip:true; contentWidth:availableWidth
                ColumnLayout {
                    x:26; y:20; width:parent.width-52; spacing:12
                    RowLayout {
                        Heading { text:"安全中心"; Layout.fillWidth:true }
                        Action { visible:chat.secure; text:"刷新状态"; onClicked:chat.audit() }
                    }
                    component Block: Rectangle {
                        property string heading
                        property string lines
                        Layout.fillWidth:true; implicitHeight:content.implicitHeight+28
                        color:t.panel; border.color:t.line; radius:12
                        ColumnLayout {
                            id:content; x:16; y:13; width:parent.width-32; spacing:6
                            Label { text:content.parent.heading; font.bold:true; color:t.accent }
                            Label { text:content.parent.lines; Layout.fillWidth:true; wrapMode:Text.Wrap; color:t.ink; textFormat:Text.PlainText; lineHeight:1.2 }
                        }
                    }
                    Block {
                        heading:"通信与设备"
                        lines:(info.tls && info.certificate ? "TLS 1.3 · 服务器证书已验证" : "未确认安全连接")+
                            "    客户端 "+(info.client || "—")+"    服务器自报 "+(info.server || "—")+
                            "\n"+(info.identity ? "Signal 身份可用" : "身份待检查")+"    设备 "+(info.device || "—")+"    "+(info.account || "")+
                            "\n签名密钥 "+(info.signedAt ? "第 "+info.epoch+" 代 · "+Qt.formatDateTime(new Date(info.signedAt),"yyyy-MM-dd hh:mm") : "待检查")+
                            "    服务器库存 "+(info.stock>=0 ? info.stock : "未知")+(info.failed ? " · 补充失败" : info.pending ? " · 等待确认" : "")
                    }
                    Block {
                        heading:"联系人身份"
                        lines:"已核验   "+((info.verified || []).join("、") || "—")+"\n未核验   "+((info.unknown || []).join("、") || "—")+
                            "\n身份变化   "+((info.changed || []).join("、") || "—")+"    群成员变化提醒 "+(info.alerts ?? "—")+
                            "\n在联系人会话中，通过独立渠道核对二维码或 60 位安全号码。"
                    }
                    Block {
                        heading:"本地隐私"
                        lines:(info.archive ? "加密历史已打开" : "加密历史未确认")+"    "+(win.gate && win.gate.enabled ? "应用锁已启用 · "+(win.gate.minutes ? win.gate.minutes+" 分钟" : "空闲锁定关闭") : "应用锁未启用")+
                            "\n启动时检查受控暂存目录。导出文件由你保管，无法保证物理擦除。"
                    }
                    RowLayout {
                        Caption { text:"应用内新消息提示" }
                        ComboBox { model:["发送者和正文","仅发送者","仅新消息","关闭"]; currentIndex:prefs.alerts; onActivated:{ prefs.alerts=currentIndex; toast.text="" } }
                    }
                    RowLayout {
                        visible:!!win.gate
                        Action { text:win.gate && win.gate.enabled ? "管理应用锁" : "启用应用锁"; onClicked:lockForm.open() }
                        Action { visible:!!win.gate && win.gate.enabled; text:"立即锁定   Ctrl+L"; onClicked:win.gate.lock() }
                    }
                    RowLayout {
                        visible: chat.accounts
                        Caption { text:"聊天背景" }
                        ComboBox { model:["纯色","随笔","等高线","星图"]; currentIndex:prefs.paper; onActivated:prefs.paper=currentIndex }
                    }
                    RowLayout {
                        Action { visible:chat.accounts && chat.state==="online"; text:"个人资料"; onClicked:profileDialog.open() }
                        Action { visible:chat.accounts && chat.state==="online"; text:"修改密码"; onClicked:passwordDialog.open() }
                        Switch { text:"减少动画"; checked:prefs.reduced; onToggled:prefs.reduced=checked }
                        Switch { text:"深色主题"; checked:prefs.night; onToggled:prefs.night=checked }
                    }
                    Caption { Layout.fillWidth:true; wrapMode:Text.Wrap; Layout.bottomMargin:42
                        text:chat.secure ? "服务器仍能看到通信双方。应用锁无法抵御同一系统用户权限的恶意软件。" : "当前为 TLS 基准测试客户端。" }
                }
            }
            ScrollView {
                contentWidth:availableWidth; clip:true
                ColumnLayout {
                    x:24; y:24; width:Math.min(560,parent.width-48); spacing:12
                    Heading { text:"好友管理" }
                    RowLayout {
                        Layout.fillWidth:true
                        Field { id:query; Layout.fillWidth:true; placeholderText:"输入完整用户名"; onAccepted:chat.search(text) }
                        Action { text:"查找"; onClicked:chat.search(query.text) }
                    }
                    RowLayout {
                        visible:chat.accounts && !!chat.match.account; Layout.fillWidth:true
                        Avatar { t:win.colors; key:chat.accounts && chat.match.account ? "p/"+chat.match.account : ""; name:chat.accounts ? chat.match.name || "" : ""; glyph:chat.accounts ? chat.match.avatar || "" : "" }
                        Caption { Layout.fillWidth:true; text:chat.accounts && chat.match.account ? chat.match.name+"  @"+chat.match.username : "" }
                        Action { text:"发送申请"; onClicked:chat.relate(chat.match.account,"request") }
                    }
                    Caption {
                        text:chat.notice==="contact_updated" ? "好友关系已更新。" :
                             chat.notice==="contact_unavailable" ? "该操作不可用，请检查申请或黑名单。" : chat.notice
                        Layout.fillWidth:true; wrapMode:Text.Wrap
                    }
                    Heading { text:"好友申请" }
                    Repeater {
                        model:chat.accounts ? chat.requests : []
                        delegate:RowLayout {
                            required property var modelData
                            Layout.fillWidth:true
                            Caption { id:request; ContextMenu.menu:PopupList {
                                Choice { symbol:"copy"; text:"复制用户名"; onTriggered:{handle.text=modelData.username;handle.selectAll();handle.copy();handle.clear()} }
                                Choice { symbol:"users"; text:"接受"; visible:!!modelData.incoming; onTriggered:chat.relate(modelData.account,"accept") }
                                Choice { symbol:"x"; danger:true; text:"拒绝"; visible:!!modelData.incoming; onTriggered:chat.relate(modelData.account,"reject") }
                            }
                            TextEdit { id:handle; visible:false; textFormat:TextEdit.PlainText }
 Layout.fillWidth:true; text:modelData.name+"  @"+modelData.username+(modelData.incoming ? "" : " · 等待同意") }
                            Action { visible:modelData.incoming; text:"接受"; onClicked:chat.relate(modelData.account,"accept") }
                            Action { visible:modelData.incoming; text:"拒绝"; onClicked:chat.relate(modelData.account,"reject") }
                        }
                    }
                    Heading { text:"黑名单" }
                    Repeater {
                        model:chat.accounts ? chat.blocks : []
                        delegate:RowLayout {
                            required property var modelData
                            Layout.fillWidth:true
                            Caption { Layout.fillWidth:true; text:modelData.name+"  @"+modelData.username }
                            Action { text:"解除"; onClicked:chat.relate(modelData.account,"unblock") }
                        }
                    }
                }
            }
        }
    }
}
