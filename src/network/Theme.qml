import QtQuick
QtObject {
    property bool dark: false
    property int speed:0
    readonly property int corner:10
    readonly property int heading:19
    readonly property int small:12
    Behavior on canvas { ColorAnimation { duration:speed } }
    property color mist: dark ? "#153435" : "#d9eee9"
    property color lilac: dark ? "#26273e" : "#e2e6f7"
    property color canvas: dark ? "#19242e" : "#f3f6fa"
    property color panel: dark ? "#263441" : "#ffffff"
    property color ink: dark ? "#edf7f1" : "#183532"
    property color muted: dark ? "#abc3ba" : "#516d63"
    property color accent: dark ? "#94ddba" : "#176549"
    property color wash: dark ? "#22514e" : "#d5eee7"
    property color line: dark ? "#38514a" : "#dbe3e9"
}
