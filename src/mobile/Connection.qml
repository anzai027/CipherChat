import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: page
    readonly property var ui: ApplicationWindow.window
    readonly property var t: ui.colors
    property bool initial: false
    property int mode: phone.mode
    readonly property string fingerprint:phone.prints[mode]||""
    readonly property bool saved:!initial && !!fingerprint && mode===phone.mode && (mode!==2 ||
        (!phone.selectedRoot && address.text.trim()===phone.host && Number(port.text)===phone.port))
    property string result
    property bool passed:false
    onSavedChanged:result=""
    Connections {
        target:phone
        function onTested(ok,issue) {
            if (!page.saved) return
            page.passed=ok
            page.result=ok ? "连接成功，已核对服务器身份" : issue||"连接失败，请检查地址和证书"
            Qt.callLater(function() {
                if (scroll) scroll.contentY=Math.max(0,scroll.contentHeight-scroll.height)
            })
        }
    }
    spacing: 0
    RowLayout {
        visible:!page.initial
        Layout.fillWidth: true;Layout.margins:8
        Hit { symbol:"back";label:"返回";onClicked:page.ui.back() }
        Ink { Layout.fillWidth:true;text:"连接设置";size:20;bold:true }
    }
    Flickable {
        id:scroll
        Layout.fillWidth:true;Layout.fillHeight:true;clip:true
        contentHeight:body.y+body.implicitHeight+24;boundsBehavior:Flickable.StopAtBounds
        function reveal() {
            const field=address.activeFocus ? address : port.activeFocus ? port : null
            if (!field) return
            const top=field.mapToItem(contentItem,0,0).y
            if (top<contentY) contentY=Math.max(0,top-12)
            else if (top+field.height+24>contentY+height)
                contentY=Math.min(contentHeight-height,Math.max(0,top+field.height+24-height))
        }
        onHeightChanged:Qt.callLater(reveal)
        ColumnLayout {
            id:body;spacing:16
            width:Math.min(page.initial ? 426 : 520,parent.width-(page.initial ? 48 : 36));anchors.horizontalCenter:parent.horizontalCenter
            y:page.initial && page.width>=400 && scroll.height>implicitHeight+60 ? Math.max(8,(scroll.height-implicitHeight)*0.44) : 8
            Ink { visible:page.initial;Layout.fillWidth:true;text:"连接设置";size:25;bold:true }
            Ink {
                visible:page.initial;Layout.fillWidth:true;size:15;wrapMode:Text.Wrap;color:page.t.muted
                text:"请向管理员索取服务器地址、端口和公开根证书。"
            }
            Repeater {
                model:[["本地模拟器","通过宿主机连接开发服务器"],["Azure 服务器","使用安装包内已核对的远程配置"],["自定义连接","输入地址，选择管理员提供的证书"]]
                delegate: ChoiceRow {
                    required property int index
                    required property var modelData
                    visible:!page.initial && (index===2 || (index===0 && phone.local) || (index===1 && !!chat.azure))
                    Layout.fillWidth:true;text:modelData[0];detail:modelData[1]
                    symbol:index===page.mode ? "tick":"server";arrow:false
                    background: Rectangle { radius:16;color:index===page.mode ? page.t.wash:page.t.panel }
                    onClicked:page.mode=index
                }
            }
            Ink { visible:page.ui.apple && page.mode===2;Layout.fillWidth:true;text:"服务器地址";color:page.t.muted;size:14;Layout.bottomMargin:-9 }
            Field { id:address;onActiveFocusChanged:scroll.reveal();onAccepted:port.forceActiveFocus();visible:page.mode===2;Layout.fillWidth:true;placeholderText:page.ui.apple ? "域名或 IP 地址" : "服务器地址";text:phone.mode===2 ? phone.host:"";inputMethodHints:Qt.ImhNoFullscreen | Qt.ImhUrlCharactersOnly }
            Ink { visible:page.ui.apple && page.mode===2;Layout.fillWidth:true;text:"端口";color:page.t.muted;size:14;Layout.bottomMargin:-9 }
            Field { id:port;onActiveFocusChanged:scroll.reveal();onAccepted:page.ui.blur();visible:page.mode===2;Layout.fillWidth:true;placeholderText:"端口";text:String(phone.port);inputMethodHints:Qt.ImhNoFullscreen | Qt.ImhDigitsOnly;maximumLength:5 }
            Hit { text:"选择公开根证书";symbol:"folder";visible:page.mode===2;soft:true;Layout.fillWidth:true;onClicked:phone.choose("certificate") }
            Ink { Layout.fillWidth:true;wrapMode:Text.Wrap;size:14;text:page.initial ? "仅选择一张 PEM 格式的公开根证书。保存前，请与管理员核对证书指纹。" : "请通过可信渠道核对服务器和证书。证书不匹配时，应用会拒绝连接。";color:page.t.muted }
            Ink { Layout.fillWidth:true;wrapMode:Text.WrapAnywhere;size:13;visible:!!text;text:page.fingerprint ? "证书指纹（SHA-256）\n"+page.fingerprint : "";color:page.t.muted }
            Ink { Layout.fillWidth:true;wrapMode:Text.Wrap;size:13;visible:!page.initial && page.mode===2 && !page.saved;text:"更改地址、端口或根证书将使用独立的本机资料。";color:page.t.muted }
            Hit { Layout.fillWidth:true;text:page.initial ? "保存并继续" : "保存连接";solid:true;enabled:!phone.busy && !!page.fingerprint && (page.mode!==2 || (!!address.text.trim() && !!port.text));onClicked:phone.configure(page.mode,address.text,Number(port.text)) }
            Hit {
                Layout.fillWidth:true;text:phone.busy?"正在验证…":phone.needsLocal?"允许访问局域网":"验证已保存的连接"
                visible:page.saved;enabled:!phone.busy
                onClicked:{ page.result="";page.ui.blur();phone.probe() }
            }
            Ink {
                Layout.fillWidth:true;text:page.result;visible:!!text
                horizontalAlignment:Text.AlignHCenter;wrapMode:Text.Wrap;size:14
                color:page.passed ? page.t.accent : page.t.danger
            }
        }
    }
}
