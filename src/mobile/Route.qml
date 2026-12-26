import QtQuick
import QtQuick.Controls.Basic

Loader {
    id: route
    readonly property var ui: ApplicationWindow.window
    property real distance: 22
    property real swipe: 0
    transform: [Translate { id:offset },Translate { x:route.swipe }]
    onLoaded: reveal()
    function reveal() {
        if (ui && !ui.colors.reduced) move.restart()
    }
    ParallelAnimation {
        id:move
        NumberAnimation { target:offset;property:"x";from:route.distance;to:0;duration:200;easing.type:Easing.OutCubic }
        NumberAnimation { target:route;property:"opacity";from:0.56;to:1;duration:150;easing.type:Easing.OutCubic }
    }
}
