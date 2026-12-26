import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ColumnLayout {
    id: page
    readonly property var ui: ApplicationWindow.window
    readonly property var t: ui.colors
    property int mode: phone.mode
    spacing: 0
    RowLayout {
        Layout.fillWidth: true;Layout.margins:8
        Hit { symbol:"back";label:"返回";onClicked:page.ui.back() }
        Ink { Layout.fillWidth:true;text:"连接设置";size:20;bold:true }
    }
    Flickable {
        Layout.fillWidth:true;Layout.fillHeight:true;clip:true
        contentHeight:body.implicitHeight+36;boundsBehavior:Flickable.StopAtBounds
        ColumnLayout {
            id:body;spacing:16
            width:Math.min(520,parent.width-36);anchors.horizontalCenter:parent.horizontalCenter
            Repeater {
                model:[["本地模拟器","通过宿主机连接开发服务器"],["Azure 服务器","使用安装包内已核对的远程配置"],["自定义连接","输入地址，选择管理员提供的证书"]]
                delegate: ChoiceRow {
                    required property int index
                    required property var modelData
                    visible:index===2 || (index===0 && phone.local) || (index===1 && !!chat.azure)
                    Layout.fillWidth:true;text:modelData[0];detail:modelData[1]
                    symbol:index===page.mode ? "tick":"server";arrow:false
                    background: Rectangle { radius:16;color:index===page.mode ? page.t.wash:page.t.panel }
                    onClicked:page.mode=index
                }
            }
            Field { id:address;visible:page.mode===2;Layout.fillWidth:true;placeholderText:"服务器地址";text:phone.mode===2 ? phone.host:"";inputMethodHints:Qt.ImhUrlCharactersOnly }
            Field { id:port;visible:page.mode===2;Layout.fillWidth:true;placeholderText:"端口";text:String(phone.port);inputMethodHints:Qt.ImhDigitsOnly;maximumLength:5 }
            Hit { text:"选择公开根证书";symbol:"folder";visible:page.mode===2;soft:true;Layout.fillWidth:true;onClicked:phone.choose("certificate") }
            Ink { Layout.fillWidth:true;wrapMode:Text.Wrap;size:14;text:"请通过可信渠道核对服务器和证书。证书不匹配时，应用会拒绝连接。";color:page.t.muted }
            Ink { Layout.fillWidth:true;wrapMode:Text.WrapAnywhere;size:13;visible:!!text;text:phone.fingerprint ? "证书指纹（SHA-256）\n"+phone.fingerprint : "";color:page.t.muted }
            Hit { Layout.fillWidth:true;text:"保存连接";solid:true;enabled:!phone.busy;onClicked:phone.configure(page.mode,address.text,Number(port.text)) }
            Hit { Layout.fillWidth:true;text:phone.busy?"正在验证…":"验证已保存的连接";visible:page.mode===phone.mode;enabled:!phone.busy;onClicked:phone.probe() }
        }
    }
}
