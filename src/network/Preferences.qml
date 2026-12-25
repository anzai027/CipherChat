import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

RowLayout {
    id:page
    spacing:0
    required property var t
    required property var client
    required property var gate
    required property var prefs
    required property var info
    property bool audit:false
    property bool managed:false
    property string section:"general"
    property bool reveal:false
    readonly property bool tech:section==="advanced"
    readonly property bool privacy:section==="privacy"
    readonly property string heading:({general:"常规",privacy:"隐私与安全",devices:"设备与连接",safety:"安全中心",advanced:"高级安全信息"})[section]
    readonly property bool identity:!!info.identity && !!info.archive
    readonly property string timerText:gate && gate.enabled ?
        (gate.minutes ? "空闲 "+gate.minutes+" 分钟后自动锁定" : "仅手动锁定") : "未启用"
    readonly property var changed:info.changed || []
    function browse(key) {
        section=key
        audit=key==="safety" || key==="advanced"
        if ((audit || key==="devices") && client.secure && client.state==="online") client.audit()
    }
    onAuditChanged: {
        if (audit && !tech) section="safety"
        if (!audit && (tech || section==="safety")) section="general"
    }
    onVisibleChanged:if (!visible) reveal=false
    signal profile()
    signal password()
    signal lock()
    signal silence()
    readonly property bool secure:!!info.tls && !!info.certificate
    readonly property bool account:client.accounts && client.state==="online"

    // 只为当前栏目创建控件。
    component Area:Loader {
        Layout.fillWidth:true
        active:visible && page.client.state==="online"
        focus:visible
    }
    component Section:Label {
        Layout.fillWidth:true
        Layout.topMargin:8
        font.pixelSize:page.t.caption
        font.weight:page.t.bold
        color:page.t.accent
        textFormat:Text.PlainText
    }
    component Hint:Label {
        Layout.fillWidth:true
        color:page.t.muted
        font.pixelSize:page.t.caption
        textFormat:Text.PlainText
        wrapMode:Text.Wrap
        lineHeight:page.t.leading
    }
    component Rule:Rectangle { Layout.fillWidth:true; implicitHeight:1; color:page.t.line }
    component Option:RowLayout {
        id:row
        required property string label
        property string caption:""
        property string symbol:""
        Layout.fillWidth:true
        Layout.minimumHeight:41
        spacing:12
        Glyph { visible:!!row.symbol; symbol:row.symbol; tint:page.t.icon; Layout.preferredWidth:20; Layout.preferredHeight:20 }
        ColumnLayout {
            Layout.fillWidth:true; spacing:3
            Label { Layout.fillWidth:true; text:row.label; color:page.t.ink; textFormat:Text.PlainText; wrapMode:Text.Wrap }
            Hint { visible:!!text; text:row.caption }
        }
    }
    component Fact:RowLayout {
        id:fact
        required property string label
        required property string value
        property color hue:page.t.ink
        spacing:16; Layout.fillWidth:true; Layout.minimumHeight:23
        Label { text:fact.label; color:page.t.muted; font.pixelSize:page.t.caption
            Layout.alignment:Qt.AlignTop; Layout.preferredWidth:88 }
        Label { text:fact.value; color:fact.hue; font.pixelSize:page.t.body
            Layout.fillWidth:true; wrapMode:Text.Wrap; textFormat:Text.PlainText }
    }
    component Link:ItemDelegate {
        id:link
        focusPolicy:Qt.StrongFocus
        required property string symbol
        implicitHeight:44
        Layout.fillWidth:true; leftPadding:13; hoverEnabled:true
        scale:down ? 0.98 : 1
        Behavior on scale { NumberAnimation { duration:page.t.press; easing.type:page.t.curve } }
        contentItem:RowLayout {
            spacing:12
            Glyph { symbol:link.symbol; tint:link.checked ? page.t.accent : page.t.icon }
            Label { Layout.fillWidth:true; text:link.text; color:link.checked ? page.t.accent : page.t.ink
                font.weight:link.checked ? page.t.bold : Font.Normal; elide:Text.ElideRight }
        }
        background:Rectangle { radius:10
            border.color:link.visualFocus ? page.t.accent : Qt.alpha(page.t.accent,0)
            color:link.checked ? page.t.wash : link.hovered || link.visualFocus ? page.t.over : Qt.alpha(page.t.over,0)
            Behavior on color { enabled:!page.t.switching; ColorAnimation { duration:page.t.hover; easing.type:page.t.curve } } }
    }
    Rectangle {
        color:page.t.panel
        Layout.fillHeight:true
        Layout.preferredWidth:Math.max(192,Math.min(280,page.width*0.25))
        ColumnLayout {
            anchors.fill:parent; anchors.margins:14; spacing:6
            Label { text:"设置"; color:page.t.ink; font.pixelSize:page.t.heading
                font.weight:page.t.bold; leftPadding:8; Layout.topMargin:6; Layout.bottomMargin:16 }
            Link { text:"常规"; symbol:"settings"; objectName:"generalLink"
                checked:page.section==="general"; onClicked:page.browse("general") }
            Link { text:"隐私与安全"; symbol:"lock-keyhole"; objectName:"privacyLink"
                checked:page.privacy; visible:page.client.secure || !!page.gate; onClicked:page.browse("privacy") }
            Link { text:"设备与连接"; symbol:"monitor"; objectName:"devicesLink"
                checked:page.section==="devices"; onClicked:page.browse("devices") }
            Link { text:"安全中心"; symbol:"shield-check"; objectName:"securityLink"
                checked:page.audit; visible:page.client.secure; onClicked:page.browse("safety") }
            Item { Layout.fillHeight:true }
            Hint { leftPadding:9; text:"CipherChat"+(page.info.client ? "   "+page.info.client : "") }
        }
    }
    ScrollView {
        id:scroll
        Layout.fillHeight:true; Layout.fillWidth:true
        clip:true; contentWidth:availableWidth
        contentHeight:content.implicitHeight+56
        objectName:"preferenceScroll"
        Connections {
            target:page
            function onSectionChanged() {
                page.reveal=false
                scroll.contentItem.contentY=0
                fade.restart()
            }
        }
        NumberAnimation { id:fade; target:content; property:"opacity"; from:0.72; to:1
            duration:page.t.appear; easing.type:page.t.curve }
        ColumnLayout {
            id:content
            width:Math.min(scroll.availableWidth-48,666); x:Math.round((scroll.availableWidth-width)/2); y:24
            spacing:12
            RowLayout {
                Layout.fillWidth:true
                Press { t:page.t; visible:page.tech; objectName:"backSafety"; text:"返回"
                    onClicked:page.browse("safety") }
                Label { text:page.heading; font.pixelSize:page.t.title
                    font.weight:page.t.bold; color:page.t.ink; Layout.fillWidth:true }
                Tool { theme:page.t; visible:page.audit; text:"刷新安全状态"; symbol:"sync"
                    onClicked:page.client.audit() }
            }
            Area {
                visible:page.section==="general"
                sourceComponent:ColumnLayout {
                    spacing:12
                    RowLayout {
                        visible:page.account; Layout.fillWidth:true; spacing:14
                        Avatar {
                            t:page.t; implicitWidth:54; implicitHeight:54
                            name:page.account ? page.client.profile.name || "" : ""
                            key:page.account ? "p/"+page.client.profile.account : ""
                            glyph:page.account ? page.client.profile.avatar || "" : ""
                        }
                        ColumnLayout {
                            Layout.fillWidth:true; spacing:3
                            Label { text:page.account ? page.client.profile.name || "" : ""; textFormat:Text.PlainText
                                Layout.fillWidth:true; elide:Text.ElideRight; font.weight:page.t.bold; color:page.t.ink; font.pixelSize:16 }
                            Hint { text:page.account ? "@"+(page.client.profile.username || "") : "" }
                        }
                        Press { t:page.t; text:"编辑资料"; objectName:"editProfile"; onClicked:page.profile() }
                    }
                    Rule { visible:page.account }
                    Section { text:"外观" }
                    Toggle {
                        t:page.t; objectName:"nightSwitch"; text:"深色主题"; symbol:"moon"
                        checked:page.prefs.night
                        onToggled:page.prefs.night=checked
                    }
                    Toggle {
                        t:page.t; objectName:"motionSwitch"; text:"减少动画"; symbol:"motion"
                        hint:!page.managed ? "" : Qt.application.arguments.includes("--reduce-motion") ?
                            "本次启动已关闭动画" : "已跟随 Windows 设置"
                        enabled:!page.managed
                        checked:page.managed || page.prefs.reduced
                        onToggled:page.prefs.reduced=checked
                    }
                    Label { visible:page.account; text:"聊天背景"; color:page.t.ink }
                    RowLayout {
                        visible:page.account; Layout.fillWidth:true; spacing:10
                        Repeater {
                            id:papers
                            readonly property int choice:page.prefs.paper>=0 && page.prefs.paper<count ? page.prefs.paper : 0
                            model:page.account ? ["纯色","随笔","等高线","星图"] : []
                            delegate:AbstractButton {
                                id:sample
                                required property int index
                                required property string modelData
                                objectName:"wallpaper"+index
                                Layout.fillWidth:true; Layout.preferredWidth:100; implicitHeight:Math.max(100,Math.min(148,page.height*0.18))
                                checked:papers.choice===index
                                text:modelData; hoverEnabled:true
                                focusPolicy:checked || activeFocus ? Qt.StrongFocus : Qt.ClickFocus
                                Accessible.role:Accessible.RadioButton
                                Accessible.name:text
                                Accessible.checked:checked
                                function choose(step) {
                                    const other=papers.itemAt((index+step+papers.count)%papers.count)
                                    if (!other) return
                                    other.forceActiveFocus(Qt.TabFocusReason)
                                    page.prefs.paper=other.index
                                }
                                Keys.onLeftPressed:choose(-1)
                                Keys.onRightPressed:choose(1)
                                Keys.onUpPressed:choose(-1)
                                Keys.onDownPressed:choose(1)
                                onClicked:page.prefs.paper=index
                                contentItem:Column {
                                    spacing:5
                                    Rectangle {
                                        width:parent.width; height:sample.height-28; color:page.t.paper; radius:10
                                        Image {
                                            anchors.fill:parent; anchors.margins:5
                                            sourceSize:Qt.size(360,360)
                                            source:sample.index && page.t.art ? page.t.art.wallpaper(sample.index,page.t.dark) : ""
                                            opacity:page.t.dark ? 0.4 : 0.44
                                            fillMode:Image.PreserveAspectCrop; clip:true; mipmap:true
                                        }
                                        Rectangle {
                                            objectName:"paperEdge"
                                            anchors.fill:parent; radius:parent.radius; color:"transparent"
                                            property real hover:sample.hovered ? 1 : 0
                                            border.width:sample.checked ? 2 : 1
                                            border.color:sample.checked || sample.visualFocus ? page.t.accent :
                                                Qt.tint(page.t.line,Qt.alpha(page.t.accent,hover))
                                            Behavior on hover {
                                                NumberAnimation { duration:page.t.hover; easing.type:page.t.curve }
                                            }
                                        }
                                        Rectangle {
                                            anchors.fill:parent; anchors.margins:-3
                                            radius:13; color:"transparent"
                                            border.color:page.t.accent; visible:sample.visualFocus
                                        }
                                        Rectangle {
                                            visible:sample.checked
                                            anchors.right:parent.right; anchors.bottom:parent.bottom; anchors.margins:6
                                            width:17; height:17; radius:9; color:page.t.solid
                                            Glyph { anchors.centerIn:parent; width:13; height:13; symbol:"tick"; tint:page.t.solidText }
                                        }
                                    }
                                    Label { anchors.horizontalCenter:parent.horizontalCenter
                                        text:sample.text; font.pixelSize:page.t.caption
                                        font.weight:sample.checked ? page.t.bold : Font.Normal
                                        color:sample.checked ? page.t.accent : page.t.muted }
                                }
                            }
                        }
                    }
                    Hint { visible:!page.client.secure; text:"当前为测试连接，服务器可读取消息正文。" }
                }
            }
            Area {
                visible:page.privacy
                sourceComponent:ColumnLayout {
                    spacing:12
                    Section { text:"通知隐私"; visible:page.client.secure }
                    Option {
                        label:"应用内消息提示"; symbol:"bell"; visible:page.client.secure
                        Selector { t:page.t; model:["发送者和正文","仅发送者","仅新消息","关闭"]; objectName:"alertSelect"
                            Accessible.name:"应用内消息提示"; currentIndex:page.prefs.alerts
                            onActivated:{ page.prefs.alerts=currentIndex; page.silence() } }
                    }
                    Hint { visible:page.client.secure; text:"锁定时不显示消息提示。" }
                    Rule { visible:!!page.gate && page.client.secure }
                    Section { text:"本机保护"; visible:!!page.gate }
                    Option {
                        label:"应用锁与自动锁定"; visible:!!page.gate; symbol:"lock-keyhole"
                        caption:page.timerText
                        Press { t:page.t; text:page.gate && page.gate.enabled ? "管理" : "启用"
                            objectName:"configureLock"; onClicked:page.lock() }
                        Press { t:page.t; visible:!!page.gate && page.gate.enabled; text:"立即锁定"
                            objectName:"lockNow"; onClicked:page.gate.lock() }
                    }
                    Hint { visible:!!page.gate; text:"按 Ctrl+L 可立即锁定。应用锁无法防范使用同一系统账号的恶意软件。" }
                    Rule { visible:page.account }
                    Section { text:"账号安全"; visible:page.account }
                    Option {
                        visible:page.account; label:"登录密码"; symbol:"user-round"
                        Press { t:page.t; text:"修改密码"; objectName:"changePassword"; onClicked:page.password() }
                    }
                }
            }
            Area {
                visible:page.section==="devices"
                sourceComponent:ColumnLayout {
                    spacing:14
                    Section { text:"当前设备" }
                    Option {
                        symbol:"monitor"; label:"这台电脑"
                        caption:page.account ? "@"+(page.client.profile.username || "") : page.client.nick || ""
                    }
                    Option {
                        symbol:page.secure ? "shield-check" : "server"
                        label:page.secure ? "已安全连接" : page.client.secure ? "正在检查连接…" : "测试连接"
                        caption:page.client.secure ? "要更换服务器或证书，请退出登录后打开连接设置。" : "服务器可读取消息正文。"
                    }
                    Rule {}
                    Option {
                        symbol:"exit"; label:"退出当前账号"
                        caption:page.account ? "本机聊天记录会保留。" : ""
                        Press { t:page.t; text:"退出登录"; danger:true; objectName:"signOut"
                            onClicked:page.client.logout() }
                    }
                }
            }
            Area {
                visible:page.section==="safety"
                sourceComponent:ColumnLayout {
                    spacing:12
                    Section { text:"这台电脑" }
                    Option {
                        symbol:page.secure ? "shield-check" : "server"
                        label:page.secure ? "连接已加密" : "连接状态待确认"
                        caption:page.secure ? "已验证服务器身份" : "请刷新安全状态"
                    }
                    Option {
                        symbol:page.identity ? "lock-keyhole" : "alert"
                        label:page.info.identity ? "设备身份可用" : "设备身份待检查"
                        caption:page.info.archive ? "本机聊天记录已加密" : "本机聊天记录待检查"
                    }
                    Hint { visible:!!page.info.failed; color:page.t.danger
                        text:"设备安全信息未能更新，请检查连接。其他人可能暂时无法向你发送消息。" }
                    Rule {}
                    Section { text:"联系人身份" }
                    Fact { label:"设备有变化"; visible:page.changed.length>0
                        value:page.changed.join("、"); hue:page.t.danger }
                    Fact { label:"群成员提醒"; visible:page.info.alerts>0
                        value:String(page.info.alerts || 0)+" 处设备变化，请在群资料中核对"; hue:page.t.danger }
                    Fact { label:"已核验"; visible:!!value; value:(page.info.verified || []).join("、") }
                    Fact { label:"未核验"; visible:!!value; value:(page.info.unknown || []).join("、") }
                    Hint { text:"打开联系人资料，可当面核对安全号码或通过可信渠道核对二维码。" }
                    Rule {}
                    Link { objectName:"advancedLink"; symbol:"info"; text:"高级安全信息"
                        onClicked:page.browse("advanced") }
                }
            }
            Area {
                visible:page.tech
                sourceComponent:ColumnLayout {
                    spacing:11
                    Section { text:"连接详情" }
                    Fact { label:"安全连接"; value:page.info.tls ? "TLS 1.3" : "待检查" }
                    Fact { label:"服务器证书"; value:page.info.certificate ? "已验证" : "待检查" }
                    Fact { label:"版本"; value:"客户端 "+(page.info.client || "—")+"   ·   服务器自报 "+(page.info.server || "—") }
                    Rule {}
                    Section { text:"设备与密钥" }
                    Fact { label:"Signal 身份"; value:page.info.identity ? "可用" : "待检查"; hue:page.info.identity ? page.t.accent : page.t.warning }
                    Fact { label:"签名密钥"; value:page.info.signedAt ? "第 "+page.info.epoch+" 代 · "+
                        Qt.formatDateTime(new Date(page.info.signedAt),"yyyy-MM-dd  hh:mm") : "待检查" }
                    Fact { label:"预密钥库存"; value:(page.info.stock>=0 ? String(page.info.stock) : "未知")+
                        (page.info.failed ? " · 补充失败" : page.info.pending ? " · 等待确认" : "")
                        hue:page.info.failed ? page.t.danger : page.t.ink }
                    Option {
                        label:"设备与账号编号"
                        Press { t:page.t; quiet:true; objectName:"revealDevice"; text:page.reveal ? "隐藏" : "显示"
                            onClicked:page.reveal=!page.reveal }
                    }
                    Fact { visible:page.reveal; label:"设备"; value:page.reveal ? String(page.info.device || "—") : "" }
                    Fact { visible:page.reveal; label:"账号"; value:page.reveal ? String(page.info.account || "—") : "" }
                    Rule {}
                    Section { text:"本机隐私" }
                    Fact { label:"加密记录"; value:page.info.archive ? "已打开" : "待确认" }
                    Fact { label:"应用锁"; value:page.timerText }
                    Hint { text:"服务器仍可看到通信双方。启动时会检查文件暂存目录。请保管好已导出的文件，删除不能保证彻底擦除。" }
                }
            }
        }
    }
}
