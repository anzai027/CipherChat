import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic

Flickable {
    id: gate
    readonly property var ui: ApplicationWindow.window
    readonly property var t: ui.colors
    property int mode: 0
    readonly property bool busy: chat.state==="connecting" || phone.busy
    readonly property bool shortView: height<520
    readonly property bool split:ui.apple && width>=800 && height>=520 && phone.scale<1.55
    contentWidth: width
    contentHeight: Math.max(height,box.implicitHeight+48)
    boundsBehavior: Flickable.StopAtBounds
    clip: true

    Rectangle {
        width:gate.split ? gate.width*0.43 : gate.width
        height:gate.split ? gate.contentHeight : Math.max(0,box.y+88)
        clip:true
        gradient:Gradient {
            GradientStop {position:0;color:gate.t.wash}
            GradientStop {position:1;color:gate.t.canvas}
        }
        Image {
            width:parent.width*2;height:parent.height*2
            scale:0.5;transformOrigin:Item.TopLeft
            source:chat.art.wallpaper(1,gate.t.dark)
            fillMode:Image.Tile;opacity:gate.t.dark?0.08:0.12
        }
        Rectangle {
            anchors.fill:parent
            gradient:Gradient {
                GradientStop {position:0;color:"transparent"}
                GradientStop {position:1;color:gate.t.canvas}
            }
        }
    }

    function submit() {
        if (busy) return
        if (phone.needsLocal) { ui.blur(); phone.allowLocal(); return }
        if (!user.text.trim() || !password.text || (mode===1 && !name.text.trim())) return ui.hint("请填好账号信息")
        if (!chat.validUsername(user.text)) return ui.hint("用户名需为 3 至 24 位字母、数字或下划线")
        if (chat.passwordIssue(password.text)) return ui.hint("密码需为 12 至 256 字节")
        if (mode===1 && password.text!==again.text) return ui.hint("两次输入的密码不同")
        if (mode===2 && code.text.trim().length!==32) return ui.hint("请输入 32 位恢复码")
        ui.blur()
        phone.login(user.text,password.text,name.text,mode,code.text)
        password.clear(); again.clear(); code.clear()
    }
    function switchTo(index) {
        mode=index
        chat.resetForm()
        password.clear();again.clear();code.clear()
        ui.blur()
        contentY=0
    }
    function reveal(field) {
        if (!field || !field.activeFocus) return
        const y=field.mapToItem(contentItem,0,0).y
        if (y+field.height+24>contentY+height) contentY=Math.min(contentHeight-height,y+field.height+24-height)
        else if (y<contentY) contentY=Math.max(0,y-12)
    }
    onHeightChanged:Qt.callLater(()=>reveal(ui.activeFocusItem))
    WelcomeSide { visible:gate.split;width:gate.width*0.43;height:gate.contentHeight }
    ColumnLayout {
        id:box
        x:(gate.width*(gate.split ? 1.43 : 1)-width)/2
        y:Math.max(18,(gate.height-implicitHeight)*0.42)
        width:Math.min(410,gate.width*(gate.split ? 0.57 : 1)-(gate.width<355 ? 32 : 48))
        spacing:gate.shortView?10:14
        RowLayout {
            spacing:12;Layout.fillWidth:true;visible:!gate.shortView && !gate.split
            Brand { t:gate.t;implicitWidth:50 }
            Ink { text:"CipherChat";bold:true;size:23;color:gate.t.accent;Layout.fillWidth:true }
        }
        ColumnLayout {
            spacing:6;Layout.fillWidth:true;Layout.topMargin:gate.shortView?0:13;Layout.bottomMargin:5
            Ink { Layout.fillWidth:true;size:gate.shortView?22:29;bold:true;text:[gate.ui.apple && !phone.username ? "登录账号" : "欢迎回来","创建账号","恢复设备"][gate.mode] }
            Ink {
                Layout.fillWidth:true;wrapMode:Text.Wrap;color:gate.t.muted;size:15
                text:gate.mode===2 ? "请输入管理员提供的一次性恢复码。恢复后，旧设备将失去访问权限。" :
                      gate.mode===1 ? "每个账号只能绑定一台设备。" : "登录后继续你的加密会话。"
            }
        }
        Field {
            id:user
            Layout.fillWidth:true;placeholderText:"用户名";symbol:"user-round"
            text:phone.username; maximumLength:24
            inputMethodHints:Qt.ImhNoFullscreen | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText | Qt.ImhLatinOnly
            onActiveFocusChanged:gate.reveal(this)
            onAccepted: (name.visible ? name : password).forceActiveFocus()
        }
        Field {
            id:name;visible:gate.mode===1;symbol:"square-pen"
            Layout.fillWidth:true;placeholderText:"昵称";maximumLength:24
            onActiveFocusChanged:gate.reveal(this);onAccepted:password.forceActiveFocus()
        }
        Field {
            id:password;secret:true;symbol:"lock-keyhole"
            Layout.fillWidth:true;placeholderText:gate.mode===1 ? "密码，建议至少 12 个字符" : "密码"
            onActiveFocusChanged:gate.reveal(this)
            onAccepted:{if (gate.mode===0) gate.submit(); else (again.visible ? again : code).forceActiveFocus()}
        }
        Field {
            id:again;visible:gate.mode===1;secret:true;symbol:"shield-check"
            Layout.fillWidth:true;placeholderText:"再次输入密码"
            onActiveFocusChanged:gate.reveal(this);onAccepted:gate.submit()
        }
        Field {
            id:code;visible:gate.mode===2;secret:true;maximumLength:32
            Layout.fillWidth:true;placeholderText:"一次性恢复码"
            onActiveFocusChanged:gate.reveal(this);onAccepted:gate.submit()
        }
        Ink { visible:!!text;Layout.fillWidth:true;wrapMode:Text.Wrap;text:chat.problem;color:gate.t.danger;size:14 }
        Ink {
            visible:phone.needsLocal;Layout.fillWidth:true;wrapMode:Text.Wrap;size:14;color:gate.t.muted
            text:"当前服务器在本地网络。请允许访问附近的设备后再连接，也可以在下方切换服务器。"
        }
        Hit { Layout.fillWidth:true;solid:true;implicitHeight:Math.max(54,contentItem.implicitHeight+18);enabled:!gate.busy;text:gate.busy ? "正在连接…" : phone.needsLocal?"允许访问局域网":["登录","注册","确认恢复"][gate.mode];onClicked:gate.submit() }
        Flow {
            Layout.fillWidth:true;spacing:4
            Hit { enabled:!gate.busy;text:gate.mode===0 ? "创建账号" : "返回登录";onClicked:gate.switchTo(gate.mode===0 ? 1 : 0) }
            Hit { enabled:!gate.busy;visible:gate.mode===0;text:"更换设备";onClicked:gate.switchTo(2) }
        }
        Rectangle { Layout.fillWidth:true;implicitHeight:1;color:gate.t.line }
        ChoiceRow {
            Layout.fillWidth:true;symbol:"server";leftPadding:10;rightPadding:10
            text:"连接设置";enabled:!gate.busy
            detail:phone.mode===0 ? "本地开发服务器" : phone.mode===1 ? "Azure 服务器" : "自定义服务器"
            onClicked:gate.ui.navigate("connection")
        }
    }
}
