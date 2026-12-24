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
    signal profile()
    signal password()
    signal lock()
    signal silence()
    signal servers()
    readonly property bool secure:!!info.tls && !!info.certificate
    readonly property bool account:client.accounts && client.state==="online"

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
        required property string symbol
        implicitHeight:44
        Layout.fillWidth:true; leftPadding:13; hoverEnabled:true
        contentItem:RowLayout {
            spacing:12
            Glyph { symbol:link.symbol; tint:link.checked ? page.t.accent : page.t.icon }
            Label { Layout.fillWidth:true; text:link.text; color:link.checked ? page.t.accent : page.t.ink
                font.weight:link.checked ? page.t.bold : Font.Normal; elide:Text.ElideRight }
        }
        background:Rectangle { radius:10
            color:link.checked ? page.t.wash : link.hovered || link.visualFocus ? page.t.over : "transparent"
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
                checked:!page.audit; onClicked:page.audit=false }
            Link { text:"安全中心"; symbol:"shield-check"; objectName:"securityLink"
                checked:page.audit; visible:page.client.secure; onClicked:{ page.audit=true; page.client.audit() } }
            Link { text:"服务器连接"; symbol:"server"; onClicked:page.servers() }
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
            function onAuditChanged() {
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
                Label { text:page.audit ? "安全中心" : "常规"; font.pixelSize:page.t.title
                    font.weight:page.t.bold; color:page.t.ink; Layout.fillWidth:true }
                Tool { theme:page.t; visible:page.audit; text:"刷新安全状态"; symbol:"sync"
                    onClicked:page.client.audit() }
            }
            ColumnLayout {
                Layout.fillWidth:true; spacing:12; visible:!page.audit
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
                    Press { t:page.t; text:"编辑资料"; onClicked:page.profile() }
                    Tool { theme:page.t; symbol:"lock-keyhole"; text:"修改密码"; onClicked:page.password() }
                }
                Rule { visible:page.account }
                Section { text:"外观" }
                Option {
                    label:"深色主题"; symbol:"moon"
                    Toggle { t:page.t; objectName:"nightSwitch"; Accessible.name:"深色主题"
                        checked:page.prefs.night; onToggled:page.prefs.night=checked }
                }
                Option {
                    label:"减少动画"; symbol:"motion"
                    Toggle { t:page.t; objectName:"motionSwitch"; Accessible.name:"减少动画"
                        checked:page.prefs.reduced; onToggled:page.prefs.reduced=checked }
                }
                Label { visible:page.account; text:"聊天背景"; color:page.t.ink }
                RowLayout {
                    visible:page.account; Layout.fillWidth:true; spacing:10
                    Repeater {
                        model:page.visible && page.account && !page.audit ? ["纯色","随笔","等高线","星图"] : []
                        delegate:AbstractButton {
                            id:sample
                            required property int index
                            required property string modelData
                            objectName:"wallpaper"+index
                            Layout.fillWidth:true; Layout.preferredWidth:100; implicitHeight:83
                            checked:page.prefs.paper===index
                            text:modelData; hoverEnabled:true
                            onClicked:page.prefs.paper=index
                            contentItem:Column {
                                spacing:5
                                Rectangle {
                                    width:parent.width; height:55; color:page.t.paper; radius:10
                                    Image {
                                        anchors.fill:parent; anchors.margins:5
                                        source:sample.index && page.t.art ? page.t.art.wallpaper(sample.index,page.t.dark) : ""
                                        opacity:page.t.dark ? 0.28 : 0.4
                                        fillMode:Image.PreserveAspectCrop; clip:true; mipmap:true
                                    }
                                    Rectangle {
                                        anchors.fill:parent; radius:parent.radius; color:"transparent"
                                        border.width:sample.checked ? 2 : 1
                                        border.color:sample.checked || sample.hovered || sample.visualFocus ? page.t.accent : page.t.line
                                        Behavior on border.color { ColorAnimation { duration:page.t.hover; easing.type:page.t.curve } }
                                    }
                                    Rectangle {
                                        visible:sample.checked
                                        anchors.right:parent.right; anchors.bottom:parent.bottom; anchors.margins:6
                                        width:17; height:17; radius:9; color:page.t.solid
                                        Glyph { anchors.centerIn:parent; width:13; height:13; symbol:"tick"; tint:page.t.solidText }
                                    }
                                }
                                Label { anchors.horizontalCenter:parent.horizontalCenter
                                    text:sample.text; font.pixelSize:page.t.caption; color:sample.checked ? page.t.accent : page.t.muted }
                            }
                        }
                    }
                }
                Rule {}
                Section { text:"通知与隐私" }
                Option {
                    label:"应用内消息提示"; symbol:"bell"; visible:page.client.secure
                    Selector { t:page.t; model:["发送者和正文","仅发送者","仅新消息","关闭"]; objectName:"alertSelect"
                        Accessible.name:"应用内消息提示"; currentIndex:page.prefs.alerts
                        onActivated:{ page.prefs.alerts=currentIndex; page.silence() } }
                }
                Option {
                    label:"应用锁"; visible:!!page.gate; symbol:"lock-keyhole"
                    caption:page.gate && page.gate.enabled ?
                        (page.gate.minutes ? "空闲 "+page.gate.minutes+" 分钟后锁定" : "仅手动锁定") : "未启用"
                    Press { t:page.t; text:page.gate && page.gate.enabled ? "管理" : "启用"; onClicked:page.lock() }
                    Press { t:page.t; visible:!!page.gate && page.gate.enabled; text:"立即锁定"; onClicked:page.gate.lock() }
                }
                Hint { text:page.client.secure ? "应用锁无法抵御拥有同一系统用户权限的恶意软件。" : "当前为 TLS 测试客户端，服务器可读取正文。" }
            }
            ColumnLayout {
                Layout.fillWidth:true; visible:page.audit; spacing:9
                Option {
                    label:page.secure ? "TLS 1.3 · 服务器证书已验证" : "连接状态待确认"
                    symbol:page.secure ? "shield-check" : "alert"
                    caption:"客户端 "+(page.info.client || "—")+"   ·   服务器自报 "+(page.info.server || "—")
                }
                Rule {}
                Section { text:"设备与加密" }
                Fact { label:"Signal 身份"; value:page.info.identity ? "可用" : "待检查"; hue:page.info.identity ? page.t.accent : page.t.warning }
                Fact { label:"本机设备"; value:(page.info.device || "—")+"   ·   "+(page.info.account || "—") }
                Fact { label:"签名密钥"; value:page.info.signedAt ? "第 "+page.info.epoch+" 代 · "+
                    Qt.formatDateTime(new Date(page.info.signedAt),"yyyy-MM-dd  hh:mm") : "待检查" }
                Fact { label:"预密钥库存"; value:(page.info.stock>=0 ? String(page.info.stock) : "未知")+
                    (page.info.failed ? " · 补充失败" : page.info.pending ? " · 等待确认" : "")
                    hue:page.info.failed ? page.t.danger : page.t.ink }
                Rule {}
                Section { text:"联系人身份" }
                Fact { label:"已核验"; value:(page.info.verified || []).join("、") || "—" }
                Fact { label:"未核验"; value:(page.info.unknown || []).join("、") || "—" }
                Fact { label:"身份变化"; value:(page.info.changed || []).join("、") || "—"
                    hue:(page.info.changed || []).length ? page.t.danger : page.t.ink }
                Fact { label:"群成员提醒"; value:String(page.info.alerts ?? "—") }
                Hint { text:"在联系人资料中，通过独立渠道核对二维码或 60 位安全号码。" }
                Rule {}
                Section { text:"本地隐私" }
                Fact { label:"加密历史"; value:page.info.archive ? "已打开" : "待确认" }
                Fact { label:"应用锁"; value:page.gate && page.gate.enabled ?
                    (page.gate.minutes ? "已启用 · 空闲 "+page.gate.minutes+" 分钟" : "已启用 · 手动锁定") : "未启用" }
                Hint { text:"服务器仍可看到通信双方。启动时会检查受控暂存目录。请保管好导出文件，删除无法保证物理擦除。" }
            }
        }
    }
}
