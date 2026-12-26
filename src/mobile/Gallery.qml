import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

Popup {
    id: viewer
    required property var ui
    property url photo
    property string title
    property bool previous
    property bool next
    property int step
    property bool loading:false
    property real zoom: 1
    property real dx: 0
    property real dy: 0
    readonly property real boundX: Math.max(0,(picture.paintedWidth*zoom-width)/2)
    readonly property real boundY: Math.max(0,(picture.paintedHeight*zoom-height)/2)
    readonly property bool animate: !drag.active && !pinch.active && visible && !ui.colors.reduced
    parent: Overlay.overlay
    width:parent.width;height:parent.height
    padding:0;modal:true;focus:true
    background: Rectangle { color:"#0c1316" }
    enter: Transition { NumberAnimation { property:"opacity";from:0;to:1;duration:viewer.ui.colors.menu } }
    exit: Transition { NumberAnimation { property:"opacity";to:0;duration:viewer.ui.colors.press } }
    function show(source,name,before,after) {
        photo=source;title=name;previous=before;next=after
        zoom=1;dx=0;dy=0;loading=false
        if (!visible) { step=0;open() }
    }
    function turn(direction) {
        if (loading) return
        if (direction<0 ? previous : next) {
            step=direction
            loading=true;photo="";title=""
            phone.release(direction)
        } else dx=0
    }
    function limit(n,max) { return Math.max(-max,Math.min(n,max)) }
    function magnify(value,point) {
        const old=zoom
        zoom=Math.max(1,Math.min(value,5))
        const change=zoom/old-1
        dx=limit(dx+(width/2-point.x+dx)*change,boundX)
        dy=limit(dy+(height/2-point.y+dy)*change,boundY)
    }
    onClosed: {
        photo="";title=""
        if (loading && (chat.fileBusy || chat.fileRetry)) chat.cancelFile()
        loading=false
        phone.release(0)
    }
    contentItem: Item {
        clip:true
        Connections {
            target:phone
            function onChanged() {
                Qt.callLater(function() {
                    if (viewer.visible && viewer.loading && !phone.busy) viewer.close()
                })
            }
        }
        Column {
            anchors.centerIn:parent;spacing:12
            visible:viewer.loading
            Ink { text:chat.fileStatus || "正在读取图片…";color:"white";size:14;anchors.horizontalCenter:parent.horizontalCenter }
            Hit { tone:viewer.ui.colors;text:"重试";visible:chat.fileRetry;enabled:viewer.ui.online;solid:true;anchors.horizontalCenter:parent.horizontalCenter;onClicked:chat.retryFile() }
        }
        Image {
            id:picture
            width:parent.width;height:parent.height
            fillMode:Image.PreserveAspectFit;source:viewer.photo
            autoTransform:true;cache:false;asynchronous:true
            x:viewer.dx;y:viewer.dy;scale:viewer.zoom
            onStatusChanged: {
                if (status===Image.Ready && viewer.step && !viewer.ui.colors.reduced) appear.restart()
            }
            transform:Translate { id:shift }
            NumberAnimation {
                id:appear;target:shift;property:"x";from:viewer.step*36;to:0;duration:160;easing.type:Easing.OutCubic
            }
            Behavior on x { enabled:viewer.animate;NumberAnimation{duration:150;easing.type:Easing.OutCubic} }
            Behavior on y { enabled:viewer.animate;NumberAnimation{duration:150;easing.type:Easing.OutCubic} }
            Behavior on scale { enabled:viewer.animate;NumberAnimation{duration:150;easing.type:Easing.OutCubic} }
        }
        TapHandler {
            enabled:!viewer.loading
            onDoubleTapped:point=>viewer.magnify(viewer.zoom>1 ? 1:2.4,point.position)
        }
        PinchHandler {
            id:pinch
            enabled:!viewer.loading
            target:null
            onScaleChanged:delta=>viewer.magnify(viewer.zoom*delta,centroid.position)
        }
        DragHandler {
            id:drag
            enabled:!viewer.loading
            target:null
            property real startX
            property real startY
            onActiveChanged: {
                if (active) {
                    startX=viewer.dx;startY=viewer.dy
                } else if (viewer.zoom===1 && !pinch.active) {
                    if (Math.abs(viewer.dx)>Math.min(88,viewer.width/5)) viewer.turn(viewer.dx<0?1:-1)
                    else viewer.dx=0
                }
            }
            onActiveTranslationChanged: {
                if (!active || pinch.active) return
                if (viewer.zoom>1) {
                    viewer.dx=viewer.limit(startX+activeTranslation.x,viewer.boundX)
                    viewer.dy=viewer.limit(startY+activeTranslation.y,viewer.boundY)
                } else {
                    const more=activeTranslation.x>0 ? viewer.previous : viewer.next
                    viewer.dx=activeTranslation.x*(more?1:0.16)
                }
            }
        }
        Rectangle {
            width:parent.width;height:viewer.ui.topPadding+72
            gradient:Gradient {
                GradientStop {position:0;color:"#be05090b"}
                GradientStop {position:1;color:"transparent"}
            }
            RowLayout {
                x:6;y:viewer.ui.topPadding+6;width:parent.width-12
                Hit { tone:viewer.ui.colors;symbol:"x";label:"关闭图片";tint:"white";onClicked:viewer.close() }
                Ink { Layout.fillWidth:true;text:viewer.title;size:15;bold:true;color:"white";horizontalAlignment:Text.AlignHCenter;elide:Text.ElideMiddle }
                Hit { tone:viewer.ui.colors;symbol:"download";label:"保存图片";tint:"white";enabled:!viewer.loading;onClicked:{phone.savePreview();viewer.close()} }
            }
        }
        Rectangle {
            visible:!viewer.loading
            anchors.bottom:parent.bottom;anchors.horizontalCenter:parent.horizontalCenter
            anchors.bottomMargin:Math.max(16,viewer.ui.bottomPadding+8)
            width:Math.min(parent.width-24,Math.max(210,controls.implicitWidth+20))
            height:Math.max(48,controls.implicitHeight);radius:height/2;color:"#be12191e"
            RowLayout {
                id:controls;anchors.fill:parent;spacing:5
                Hit { tone:viewer.ui.colors;symbol:"back";label:"上一张";tint:"white";enabled:viewer.previous;onClicked:viewer.turn(-1) }
                Ink { Layout.fillWidth:true;color:"white";size:13;horizontalAlignment:Text.AlignHCenter
                    text:viewer.zoom>1 ? Math.round(viewer.zoom*100)+"%" : "双击放大" }
                Hit { tone:viewer.ui.colors;symbol:"back";rotation:180;label:"下一张";tint:"white";enabled:viewer.next;onClicked:viewer.turn(1) }
            }
        }
    }
}
