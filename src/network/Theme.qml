import QtQuick
QtObject {
    property bool dark: false
    readonly property color canvas: dark ? "#132222" : "#eff4f1"
    readonly property color panel: dark ? "#1c3030" : "#ffffff"
    readonly property color ink: dark ? "#edf7f1" : "#183532"
    readonly property color muted: dark ? "#abc3ba" : "#516d63"
    readonly property color accent: dark ? "#94ddba" : "#176549"
    readonly property color wash: dark ? "#305449" : "#dcefe4"
    readonly property color line: dark ? "#38514a" : "#cadbd2"
}
