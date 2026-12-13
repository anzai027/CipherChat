import QtQuick
QtObject {
    property bool dark: false
    property int speed:0
    readonly property int corner:10
    readonly property int heading:21
    readonly property int small:12
    Behavior on panel { ColorAnimation { duration:speed } }
    Behavior on canvas { ColorAnimation { duration:speed } }
    Behavior on wash { ColorAnimation { duration:speed } }
    Behavior on ink { ColorAnimation { duration:speed } }
    Behavior on muted { ColorAnimation { duration:speed } }
    Behavior on accent { ColorAnimation { duration:speed } }
    Behavior on line { ColorAnimation { duration:speed } }
    property color canvas: dark ? "#132222" : "#eff4f1"
    property color panel: dark ? "#1c3030" : "#ffffff"
    property color ink: dark ? "#edf7f1" : "#183532"
    property color muted: dark ? "#abc3ba" : "#516d63"
    property color accent: dark ? "#94ddba" : "#176549"
    property color wash: dark ? "#305449" : "#dcefe4"
    property color line: dark ? "#38514a" : "#cadbd2"
}
