import QtQuick
import QtQuick.Controls.Basic

ComboBox {
    id:box
    required property var t
    onVisibleChanged:if (!visible && popup && popup.visible) popup.close()
    implicitWidth:178
    implicitHeight:38
    hoverEnabled:true
    leftPadding:12
    rightPadding:36
    background:Rectangle {
        color:box.hovered ? box.t.over : box.t.sunken
        radius:box.t.corner
        border.color:box.visualFocus || box.popup.visible ? box.t.accent : Qt.alpha(box.t.accent,0)
        Behavior on border.color { ColorAnimation { duration:box.t.hover; easing.type:box.t.curve } }
    }
    contentItem:Label {
        text:box.displayText
        color:box.t.ink
        elide:Text.ElideRight
        verticalAlignment:Text.AlignVCenter
        textFormat:Text.PlainText
    }
    indicator:Glyph {
        anchors.right:parent.right
        anchors.rightMargin:12
        anchors.verticalCenter:parent.verticalCenter
        width:16; height:16; tint:box.t.icon
        symbol:"chevron-right"
        rotation:box.popup.visible ? -90 : 90
        Behavior on rotation { NumberAnimation { duration:box.t.menu; easing.type:box.t.curve } }
    }
    delegate:ItemDelegate {
        required property int index
        required property var modelData
        id:option
        width:box.popup.availableWidth
        height:36
        highlighted:box.highlightedIndex===index
        hoverEnabled:true
        contentItem:Label {
            text:option.modelData
            color:option.index===box.currentIndex ? box.t.accent : box.t.ink
            rightPadding:22; leftPadding:3
            verticalAlignment:Text.AlignVCenter
            elide:Text.ElideRight
            textFormat:Text.PlainText
            Glyph { visible:option.index===box.currentIndex; symbol:"tick"; tint:box.t.accent
                width:16; height:16; anchors.verticalCenter:parent.verticalCenter; anchors.right:parent.right }
        }
        background:Rectangle {
            radius:7; color:option.highlighted || option.hovered ? box.t.wash : Qt.alpha(box.t.wash,0)
            Behavior on color { enabled:!box.t.switching; ColorAnimation { duration:box.t.press; easing.type:box.t.curve } }
        }
    }
    popup:Popup {
        objectName:box.objectName+"Popup"
        width:box.width
        y:box.height+4
        margins:8
        padding:5
        popupType:Popup.Item
        height:Math.min(box.count*36+10,Math.max(100,box.Window.height-20))
        background:Rectangle {
            radius:11; color:box.t.panel; border.color:box.t.line
            Rectangle { z:-1; y:3; x:-2; width:parent.width+4; height:parent.height+1; radius:12; color:box.t.shadow }
        }
        contentItem:ListView {
            clip:true
            model:box.delegateModel
            currentIndex:box.highlightedIndex
            boundsBehavior:Flickable.StopAtBounds
        }
        transformOrigin:Item.Top
        enter:Transition {
            NumberAnimation { property:"opacity"; from:0; to:1; duration:box.t.menu; easing.type:box.t.curve }
            NumberAnimation { property:"scale"; from:0.96; to:1; duration:box.t.menu; easing.type:box.t.curve }
        }
        // 离开当前页面时不保留旧选项。
        exit:null
    }
}
