import QtQuick
import QtQuick.Controls.Basic

Item {
    id:receipt
    required property var t
    required property string mark
    property bool animate:true
    property bool interactive:true
    property bool attachment:false
    property bool group:false
    objectName:"receipt"
    implicitWidth:21
    implicitHeight:20
    readonly property string label:({
        "sending":"发送中", "saved":"已发送",
        "double":group ? "已送达所有收件人" : "已送达",
        "read":group ? "所有收件人已读" : "已读",
        "failed":"发送失败", "unknown":"等待确认",
        "expired":group ? "部分或全部消息已过期" : "消息已过期", "invalid":group ? "部分或全部未送达" : "设备已更换，消息已失效"
    })[mark] || "等待确认"
    readonly property string explanation:attachment ? "文件消息"+label : label
    Accessible.role:Accessible.StaticText
    Accessible.name:explanation
    Accessible.ignored:!interactive
    HoverHandler { id:over; enabled:receipt.interactive }
    ToolTip {
        parent:receipt
        objectName:"statusHint"
        visible:receipt.visible && over.hovered && !!receipt.mark
        text:receipt.explanation
        delay:280
        padding:7
        horizontalPadding:10
        margins:8
        background:Rectangle { color:receipt.t.ink; radius:7 }
        contentItem:Label { text:receipt.explanation; color:receipt.t.panel; font.pixelSize:receipt.t.small }
    }
    readonly property bool trouble:["failed","invalid"].includes(mark)
    property real seen:mark==="read" ? 1 : 0
    readonly property color tint:trouble ? t.danger : mark==="unknown" ? t.warning :
                                 mark==="read" ? Qt.tint(t.muted,Qt.alpha(t.read,seen)) : t.muted
    Behavior on seen {
        enabled:targetValue===1 && receipt.animate
        NumberAnimation { duration:receipt.t.select; easing.type:receipt.t.curve }
    }
    property string previous:""
    onMarkChanged:{
        if (animate && ["saved","sending"].includes(previous) && ["double","read"].includes(mark)) grow.restart()
        previous=mark
    }
    onAnimateChanged:if (!animate) { grow.stop(); second.opacity=1 }
    NumberAnimation {
        id:grow; target:second; property:"opacity"; from:0.08; to:1; duration:receipt.t.select; easing.type:receipt.t.curve
    }
    Item {
        anchors.fill:parent
        scale:over.hovered ? 1.09 : 1
        Behavior on scale { NumberAnimation { duration:receipt.t.press; easing.type:receipt.t.curve } }
        Glyph {
            anchors.fill:parent
            symbol:({"saved":"first","double":"first","read":"first","failed":"alert","invalid":"invalid",
                     "unknown":"unknown","expired":"expired","sending":"clock"})[receipt.mark] || "unknown"
            tint:receipt.tint
        }
        Glyph {
            anchors.fill:parent
            id:second
            objectName:"secondTick"
            symbol:"second"
            tint:receipt.tint
            visible:receipt.mark==="double" || receipt.mark==="read"
            scale:0.76+0.24*opacity
        }
    }
}
