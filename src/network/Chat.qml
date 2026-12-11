import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtCore

ApplicationWindow {
    id: win
    visible: true
    width: 1040; height: 680
    minimumWidth: 700; minimumHeight: 520
    title: "CipherChat" + (chat.nick ? " · " + chat.nick : "")
    font.family: "Microsoft YaHei UI"
    font.pixelSize: 14
    Settings { id: prefs; property bool night: false; property string host: "localhost"; property int port: 8443; property string ca: "" }
    property alias night: prefs.night
    Theme { id: t; dark: prefs.night }
    color: t.canvas
    palette.windowText: t.ink; palette.text: t.ink; palette.buttonText: t.ink
    palette.base: t.panel; palette.button: t.panel; palette.highlight: t.accent
    palette.placeholderText: t.muted
    property string page: "chat"
    property bool signup: false
    property bool recovering: false
    onPageChanged: chat.reading = page === "chat" && win.active
    onActiveChanged: chat.reading = page === "chat" && win.active
    component Caption: Label { color: t.muted; font.pixelSize: 12; textFormat: Text.PlainText }
    component Heading: Label { color: t.ink; font.pixelSize: 23; font.bold: true; textFormat: Text.PlainText }
    component Action: Button {
        id: button
        implicitHeight: 38
        background: Rectangle { radius: 9; color: button.down || button.hovered ? t.wash : t.panel; border.color: t.line }
    }
    component Field: TextField {
        id: field
        leftPadding: 12
        background: Rectangle { radius: 8; color: t.panel; border.color: field.activeFocus ? t.accent : t.line }
    }
    component Avatar: Rectangle {
        property string name
        property string glyph
        width: 38; height: 38; radius: 13; color: t.wash
        Label { anchors.centerIn: parent; color: t.accent; font.bold: true; textFormat: Text.PlainText; text: parent.glyph || parent.name.slice(0,1).toUpperCase() }
    }
    Connections { target: chat
        function onEndpoint(address, number, certificate, nickname) {
            host.text = address; port.text = String(number); ca.text = certificate; nick.text = nickname
        }
        function onChanged() {
            if (chat.state === "offline") body.clear()
            if (chat.state === "online" && win.page === "login") { win.signup=false; win.recovering=false; win.page="chat" }
        }
    }
    Dialog {
        id:rotation; modal:true; anchors.centerIn:parent; width:Math.min(460,win.width-48)
        title:"接受联系人新身份"
        property string account
        onAboutToShow:account=chat.peer
        standardButtons:Dialog.Ok | Dialog.Cancel
        onAccepted:chat.replaceContact(account)
        Caption { width:parent.width; wrapMode:Text.Wrap
            text:"先通过独立渠道确认对方确实更换了设备。接受后将取消发送给旧身份的待发密文，需要重新比对安全号码。已有历史仍保留。" }
    }
    Dialog {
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
    Dialog {
        id:clearDialog; modal:true; anchors.centerIn:parent; width:Math.min(440,win.width-48)
        title:"删除本地聊天记录"
        standardButtons:Dialog.Ok | Dialog.Cancel
        onAccepted:chat.clearHistory()
        Caption { width:parent.width; wrapMode:Text.Wrap; text:"删除本设备的聊天记录。会话密钥和待发密文会保留。" }
    }
    Dialog {
        id:details; modal:true; anchors.centerIn:parent; width:Math.min(440,win.width-48)
        title:"联系人资料"
        property var person: ({})
        onAboutToShow: person=chat.contact
        background:Rectangle { color:t.panel; radius:12; border.color:t.line }
        ColumnLayout {
            width:parent.width
            Avatar { name:details.person.name || ""; glyph:details.person.avatar || "" }
            Heading { text:details.person.name || "" }
            Caption { text:details.person.username ? "@"+details.person.username : "" }
            Caption { Layout.fillWidth:true; wrapMode:Text.Wrap; text:details.person.bio || "" }
            Caption { text:chat.trust==="verified" ? "身份已核验" : chat.trust==="changed" ? "密钥已变化" : "身份未核验" }
            RowLayout {
                Action { text:"移除好友"; onClicked:{ chat.relate(details.person.account,"remove"); details.close() } }
                Action { text:"加入黑名单"; onClicked:{ chat.relate(details.person.account,"block"); details.close() } }
                Action { text:"关闭"; onClicked:details.close() }
            }
            RowLayout {
                Action { text:chat.accounts && chat.contact.pinned ? "取消置顶" : "置顶"; onClicked:chat.settings(!chat.contact.pinned,chat.contact.muted) }
                Action { text:chat.accounts && chat.contact.muted ? "取消静音" : "静音"; onClicked:chat.settings(chat.contact.pinned,!chat.contact.muted) }
                Action { text:"清空本地记录"; onClicked:{ details.close(); clearDialog.open() } }
            }
        }
    }
    Dialog {
        id:profileDialog; modal:true; anchors.centerIn:parent; width:Math.min(440,win.width-48)
        title:"个人资料"
        onAboutToShow:{ display.text=chat.profile.name || ""; glyph.text=chat.profile.avatar || ""; bio.text=chat.profile.bio || "" }
        background:Rectangle { color:t.panel; radius:12; border.color:t.line }
        ColumnLayout {
            width:parent.width
            Caption { text:chat.accounts && chat.profile.username ? "@"+chat.profile.username : "" }
            Field { id:display; Layout.fillWidth:true; placeholderText:"显示昵称"; maximumLength:24 }
            Field { id:glyph; Layout.fillWidth:true; placeholderText:"头像符号，例如 🌿"; maximumLength:6 }
            Field { id:bio; Layout.fillWidth:true; placeholderText:"个人简介"; maximumLength:192 }
            Action { text:"保存"; onClicked:{ chat.edit(display.text,glyph.text,bio.text); profileDialog.close() } }
        }
    }
    Dialog {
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
    Dialog {
        id:safety; objectName:"safetyDialog"; modal:true; anchors.centerIn:parent; width:Math.min(440,win.width-48)
        property string digits: ""
        property string account: ""
        onAboutToShow: { digits=chat.number; account=chat.peer }
        background:Rectangle { color:t.panel; radius:12; border.color:t.line }
        header:Label { padding:16; color:t.ink; font.bold:true; font.pixelSize:19; text:"核验联系人身份" }
        footer:Item { implicitHeight:50; Action { anchors.right:parent.right; anchors.rightMargin:14; text:"关闭"; onClicked:safety.close() } }
        ColumnLayout {
            width:parent.width
            Caption { text:"账号  " + safety.account; wrapMode:Text.WrapAnywhere; Layout.fillWidth:true }
            Caption { text:"通过见面或电话逐组比对双方显示的号码。"; wrapMode:Text.Wrap }
            Label { Layout.fillWidth:true; wrapMode:Text.Wrap; font.pixelSize:20; color:t.ink; text:safety.digits ? safety.digits.match(/.{1,5}/g).join("  ") : "" }
            Action { text:"我已逐组核对，一致"; enabled:chat.secure && !!safety.digits && chat.number===safety.digits && chat.peer===safety.account; onClicked:{chat.verify(safety.digits); safety.close()} }
        }
    }
    RowLayout {
        anchors.fill: parent; spacing: 0
        Rectangle {
            color: "#163c34"; Layout.fillHeight: true; Layout.preferredWidth: 76
            ColumnLayout {
                anchors.fill: parent; anchors.margins: 8; spacing: 10
                Label { Layout.alignment: Qt.AlignHCenter; Layout.topMargin: 12; Layout.bottomMargin: 28; text:"Cc"; font.pixelSize: 28; font.bold:true; color:"#bdedcc" }
                Repeater {
                    model: chat.accounts ? [{key:"chat", label:"会话"}, {key:"contacts", label:"好友"}, {key:"servers", label:"服务器"}, {key:"settings", label:"设置"}] :
                                           [{key:"chat", label:"会话"}, {key:"servers", label:"服务器"}, {key:"settings", label:"设置"}]
                    delegate: Button {
                        required property var modelData
                        Layout.fillWidth:true; implicitHeight:44
                        text:modelData.label
                        palette.buttonText: "#e2f3e8"
                        background: Rectangle { radius:9; color:win.page === modelData.key ? "#356353" : "transparent" }
                        onClicked: win.page = modelData.key
                    }
                }
                Item { Layout.fillHeight:true }
            }
        }
        Rectangle {
            visible: win.page === "chat" && chat.state === "online"
            color:t.panel; Layout.fillHeight:true; Layout.preferredWidth: win.width < 850 ? 174 : 244
            ColumnLayout {
                anchors.fill:parent; anchors.margins:16; spacing:10
                Heading { text:"会话"; Layout.topMargin:12 }
                Caption { text:chat.nick + " · 已登录"; Layout.fillWidth:true; elide:Text.ElideRight }
                ListView {
                    Layout.fillWidth:true; Layout.fillHeight:true; clip:true; spacing:4; model:chat.people
                    delegate: ItemDelegate {
                        required property var entry
                        width:ListView.view.width; height:60
                        background: Rectangle { color:chat.peer === (entry.account || entry.name) ? t.wash : "transparent"; radius:10 }
                        contentItem: RowLayout {
                            Avatar { name:entry.name; glyph:entry.avatar || "" }
                            ColumnLayout {
                                spacing:2
                                Label { text:entry.name; font.bold:true; Layout.fillWidth:true; elide:Text.ElideRight; textFormat:Text.PlainText }
                                Caption { text:(entry.online ? "在线" : "离线")+(entry.pinned ? " · 置顶" : "")+(entry.muted ? " · 静音" : "") }
                            }
                            Rectangle { visible:entry.unread > 0; implicitWidth:Math.max(22,badge.implicitWidth+10); implicitHeight:22; radius:11; color:entry.muted ? t.wash : t.accent
                                Label { id:badge; anchors.centerIn:parent; text:entry.unread; color:entry.muted ? t.muted : t.panel; font.bold:true }
                            }
                        }
                        onClicked:{ if ((entry.account || entry.name) !== chat.peer) body.clear(); chat.select(entry.account || entry.name); body.forceActiveFocus() }
                    }
                }
            }
        }
        StackLayout {
            Layout.fillHeight:true; Layout.fillWidth:true
            currentIndex: win.page === "settings" ? 2 : win.page === "servers" || chat.state !== "online" ? 0 : win.page==="contacts" ? 3 : 1
            Item {
                ScrollView {
                    anchors.fill:parent; contentWidth:availableWidth; clip:true
                    ColumnLayout {
                        width:Math.min(410,parent.width-48); x:(parent.width-width)/2; y:Math.max(24,(win.height-implicitHeight)/2); spacing:10
                        Heading { text:win.page === "servers" ? "服务器管理" : win.recovering ? "更换账号设备" : win.signup ? "注册 CipherChat" : "登录 CipherChat" }
                        Caption { text:chat.state === "online" ? "已连接 · TLS 1.3" : chat.state === "connecting" ? "正在验证并登录…" : "使用服务器提供的 CA 证书连接"; Layout.bottomMargin:8 }
                        Label { text:"服务器地址与端口" }
                        RowLayout {
                            Field { id:host; Layout.fillWidth:true; text:prefs.host; enabled:chat.state === "offline" }
                            Field { id:port; Layout.preferredWidth:78; text:String(prefs.port); validator:IntValidator { bottom:1; top:65535 } enabled:host.enabled }
                        }
                        Label { text:"CA 证书路径" }
                        Field { id:ca; Layout.fillWidth:true; text:prefs.ca; placeholderText:"ca.pem 文件的完整路径"; enabled:host.enabled }
                        Label { visible:!chat.accounts || win.signup; text:chat.accounts ? "显示昵称" : "临时昵称" }
                        Field { id:nick; visible:!chat.accounts || win.signup; Layout.fillWidth:true; placeholderText:"输入昵称"; enabled:host.enabled; onAccepted:join.clicked() }
                        Label { visible:chat.accounts; text:"用户名" }
                        Field { id:user; visible:chat.accounts; Layout.fillWidth:true; placeholderText:"3–24 位英文字母、数字或下划线"; enabled:host.enabled }
                        Label { visible:chat.accounts; text:"密码" }
                        Field { id:password; visible:chat.accounts; Layout.fillWidth:true; echoMode:TextInput.Password; enabled:host.enabled; onAccepted:join.clicked() }
                        Caption { visible:win.recovering; Layout.fillWidth:true; wrapMode:Text.Wrap
                            text:"在新的本机资料目录操作。向服务管理员领取一次性恢复码。旧会话、离线队列和信任状态不会转入新设备。" }
                        Field { id:recovery; visible:win.recovering; Layout.fillWidth:true; echoMode:TextInput.Password; enabled:host.enabled; placeholderText:"一次性恢复码" }
                        Label {
                            text: ({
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
                            id:join; palette.buttonText: t.panel; background: Rectangle { radius:9; color:t.accent } Layout.fillWidth:true; Layout.topMargin:8
                            text:chat.state === "online" ? "退出登录" : chat.state === "connecting" ? "取消连接" : win.recovering ? "确认更换设备" : win.signup ? "注册并登录" : "连接并登录"
                            onClicked: {
                                if (chat.state !== "offline") { chat.logout(); return }
                                prefs.host=host.text; prefs.port=Number(port.text); prefs.ca=ca.text
                                win.page="login"
                                if (chat.accounts) {
                                    if (win.recovering) chat.recoverAccount(host.text,Number(port.text),ca.text,user.text,password.text,recovery.text)
                                    else chat.loginAccount(host.text,Number(port.text),ca.text,nick.text,user.text,password.text,win.signup)
                                    password.clear(); recovery.clear()
                                } else chat.login(host.text,Number(port.text),ca.text,nick.text)
                            }
                        }
                        Action { visible:chat.accounts && host.enabled && !win.recovering; text:win.signup ? "已有账号，返回登录" : "创建账号"
                            onClicked:{ win.signup=!win.signup; win.page="login"; password.clear() } }
                        Action { visible:chat.accounts && host.enabled && !win.signup; text:win.recovering ? "返回登录" : "原设备已丢失"
                            onClicked:{ win.recovering=!win.recovering; win.page="login"; password.clear(); recovery.clear() } }
                        Action { visible:chat.accounts && chat.state==="online"; text:"修改密码"; onClicked:passwordDialog.open() }
                        Caption { text:chat.secure ? "此设备使用独立身份。首次聊天时请确认联系人的安全号码。" : "TLS 测试连接，服务器可读取正文。"; wrapMode:Text.Wrap; Layout.fillWidth:true }
                    }
                }
            }
            ColumnLayout {
                spacing:0
                Rectangle {
                    Layout.fillWidth:true; implicitHeight:78; color:t.panel
                    ColumnLayout { anchors.left:parent.left; anchors.leftMargin:24; anchors.verticalCenter:parent.verticalCenter; spacing:2
                        Heading { text:(chat.secure ? chat.title : chat.peer) || "聊天" }
                        Caption { text:"TLS 1.3 · 服务器证书已验证" }
                    }
                    Action { anchors.right:parent.right; anchors.rightMargin:24; anchors.verticalCenter:parent.verticalCenter
                        visible:chat.accounts && !!chat.contact.account; text:"联系人资料"; onClicked:details.open() }
                }
                ColumnLayout {
                    visible:chat.secure && !!chat.peer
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
                Item {
                    Layout.fillWidth:true; Layout.fillHeight:true
                    Caption { anchors.centerIn:parent; visible:!chat.peer; text:"从左侧选择一位在线用户开始聊天" }
                    ListView {
                        id:stream; anchors.fill:parent; anchors.margins:16; spacing:10; clip:true
                        model:chat.messages
                        onCountChanged:Qt.callLater(positionViewAtEnd)
                        delegate: Item {
                            required property var entry
                            width:ListView.view.width; height:bubble.height
                            Rectangle {
                                id:bubble; anchors.right:entry.mine ? parent.right : undefined
                                width:Math.min(parent.width*0.84, Math.max(150,words.implicitWidth+32))
                                height:inside.implicitHeight+22; color:entry.mine ? t.wash : t.panel; radius:14
                                ColumnLayout {
                                    id:inside; anchors.left:parent.left; anchors.right:parent.right; anchors.margins:14; y:10; spacing:4
                                    Caption { text:entry.sender+"  ·  "+entry.time; elide:Text.ElideRight; Layout.fillWidth:true }
                                    Caption { visible:chat.accounts && !!entry.reply; text:visible ? "↳ "+chat.reference(entry.reply) : ""; Layout.fillWidth:true; wrapMode:Text.Wrap }
                                    Label { id:words; text:entry.body; textFormat:Text.PlainText; wrapMode:Text.Wrap; Layout.fillWidth:true; color:t.ink }
                                    RowLayout {
                                        visible:(chat.accounts && !!entry.id) || (chat.secure && !!entry.retry)
                                        Action { visible:chat.accounts && !!entry.id; text:"回复"; onClicked:{ chat.quoteMessage(entry.id,entry.body); body.forceActiveFocus() } }
                                        Action { visible:chat.secure && !!entry.retry; text:"重试密文"; onClicked:chat.retry(entry.id) }
                                        Action { visible:chat.accounts && !!entry.resend; text:"重新发送"; onClicked:chat.resend(entry.id) }
                                    }
                                    Caption { visible:entry.mine; text:entry.status; Layout.fillWidth:true; wrapMode:Text.Wrap }
                                }
                            }
                        }
                    }
                }
                RowLayout {
                    visible:chat.accounts && !!chat.peer; Layout.leftMargin:16
                    Action { text:"加载更早记录"; enabled:chat.accounts && chat.older; onClicked:chat.olderHistory() }
                    Action { text:"搜索记录"; onClicked:historyDialog.open() }
                    Caption { visible:!!chat.quote; text:visible ? "回复："+chat.quote : ""; Layout.fillWidth:true; elide:Text.ElideRight }
                    Action { visible:!!chat.quote; text:"取消"; onClicked:chat.quoteMessage("","") }
                }
                RowLayout {
                    visible:!!chat.peer; Layout.fillWidth:true; Layout.margins:16
                    ScrollView {
                        Layout.fillWidth:true; Layout.preferredHeight:Math.min(104,Math.max(44,body.contentHeight+20)); clip:true
                        TextArea {
                            id:body; padding:11; background: Rectangle { color:t.panel; radius:10; border.color:body.activeFocus ? t.accent : t.line } objectName:"composer"; placeholderText:"写消息…"; wrapMode:TextEdit.Wrap
                            Keys.onPressed: event => {
                                if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && !(event.modifiers & Qt.ShiftModifier) && !inputMethodComposing) {
                                    event.accepted=true; if (send.enabled) send.clicked()
                                }
                            }
                        }
                    }
                    Action { id:send; text:"发送"; opacity:enabled ? 1 : 0.55; enabled:!!body.text.trim() && chat.state === "online" && (!chat.secure || chat.trust==="verified" || chat.trust==="unverified"); onClicked:{ if (chat.send(body.text) !== false) body.clear(); body.forceActiveFocus() } }
                }
            }
            Item {
                ColumnLayout { anchors.left:parent.left; anchors.top:parent.top; anchors.margins:32; spacing:16
                    Heading { text:"设置" }
                    Action { visible:chat.accounts && chat.state==="online"; text:"个人资料"; onClicked:profileDialog.open() }
                    Action { visible:chat.accounts && chat.state==="online"; text:"修改密码"; onClicked:passwordDialog.open() }
                    Switch { text:"深色主题"; checked:prefs.night; onToggled:prefs.night=checked }
                    Caption { text:chat.secure ? "TLS 1.3 验证服务器。Signal 会话保护消息正文。服务器仍能看到通信双方。" : "当前为 TLS 基准测试客户端。" }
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
                        Avatar { name:chat.accounts ? chat.match.name || "" : ""; glyph:chat.accounts ? chat.match.avatar || "" : "" }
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
                            Caption { Layout.fillWidth:true; text:modelData.name+"  @"+modelData.username+(modelData.incoming ? "" : " · 等待同意") }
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
