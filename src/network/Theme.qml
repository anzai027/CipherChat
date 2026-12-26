import QtQuick

QtObject {
    property var art: null
    readonly property real sheen:1.04
    readonly property real tint:dark ? 0.11 : 0.075
    readonly property color quote:dark ? "#9de6cf" : accent
    function sizeLabel(value) {
        const bytes=Number(value)
        if (!Number.isFinite(bytes) || bytes<0) return ""
        if (bytes<1000) return bytes+" 字节"
        const unit=bytes<1000000 ? 1000 : 1000000
        return (bytes/unit).toFixed(bytes<10*unit ? 1 : 0)+(unit===1000 ? " KB" : " MB")
    }
    readonly property var tones: ["#267c76","#946135","#6c62ad","#396ba7","#ae4f69",
                                   "#3c7957","#8a5699","#416e88","#af563b","#5a703d"]
    readonly property var names: dark ? ["#80dace","#ffcc93","#c4baff","#96c8ff","#ffadc4",
                                         "#93deb3","#e5afe9","#9cd3ef","#ffbaa4","#ccdf94"] : tones
    readonly property int face: 46
    readonly property int row: 68
    property bool dark: false
    property bool reduced: false
    readonly property string family: (Qt.platform.os==="android" || Qt.platform.os==="ios") ? Qt.application.font.family : "Microsoft YaHei UI"
    readonly property int small: 12
    readonly property int caption: 13
    readonly property int body: 14
    readonly property int message: 15
    readonly property int heading: 20
    readonly property int title: 24
    readonly property int bold: Font.DemiBold
    readonly property real leading: 1.18
    readonly property int unit: 4
    readonly property int pad: 12
    readonly property int gutter: 16
    readonly property int corner: 9
    readonly property int bubble: 15
    readonly property int dialog: 18
    readonly property int button: 36
    readonly property int bar: 66
    readonly property int press: reduced ? 0 : 90
    readonly property int hover: reduced ? 0 : 125
    readonly property int menu: reduced ? 0 : 130
    readonly property int select: reduced ? 0 : 165
    readonly property int appear: reduced ? 0 : 180
    readonly property int popup: reduced ? 0 : 195
    readonly property int slide: reduced ? 0 : 215
    readonly property int speed: reduced ? 0 : 235
    readonly property int curve: Easing.OutCubic

    readonly property color brand: "#106048"
    readonly property color mint: "#cdffe3"
    property color rail: dark ? "#102725" : "#114d41"
    readonly property color railInk: dark ? "#b6cfca" : "#c5e1d9"
    readonly property color railActive: dark ? "#245049" : "#337364"
    property real blend: dark ? 1 : 0
    readonly property bool switching: dark ? blend<1 : blend>0
    readonly property color washIn: Qt.rgba(0.27,0.53,0.45,dark ? (1-blend)*0.18 : blend*0.13)
    readonly property color canvas: Qt.tint(dark ? "#121e22" : "#f5f8f7",washIn)
    readonly property color panel: dark ? "#1b2b30" : "#ffffff"
    readonly property color sunken: dark ? "#102126" : "#eef3f2"
    readonly property color paper: Qt.tint(dark ? "#102124" : "#e6f1ed",washIn)
    readonly property color received: dark ? "#25383e" : "#ffffff"
    readonly property color sent: dark ? "#15564a" : "#ccf3de"
    readonly property color ink: dark ? "#eef7f5" : "#192f32"
    readonly property color muted: dark ? "#adc6c4" : "#53676b"
    readonly property color icon: dark ? "#b2cac9" : "#476460"
    readonly property color accent: dark ? "#79ddba" : "#09664e"
    readonly property color solid: dark ? "#74dcba" : "#0c7056"
    readonly property color solidText: dark ? "#0b3029" : "#ffffff"
    readonly property color wash: dark ? "#244d46" : "#dcf1e9"
    readonly property color over: dark ? "#293e42" : "#eff5f3"
    readonly property color pressed: dark ? "#30494c" : "#dcebe6"
    readonly property color line: dark ? "#30454a" : "#dde7e4"
    readonly property color danger: dark ? "#ffa8a0" : "#b52d36"
    readonly property color warning: dark ? "#ffcf86" : "#8b5009"
    readonly property color read: dark ? "#80d6ff" : "#0569b4"
    readonly property color online: dark ? "#58daa1" : "#1db57d"
    readonly property color shadow: dark ? "#3804090b" : "#14133932"
    readonly property color veil: dark ? "#83040e12" : "#520e2928"
    readonly property color mist: dark ? "#153435" : "#d9eee9"
    readonly property color lilac: dark ? "#16252c" : "#ebf4f1"
    Behavior on blend { NumberAnimation { duration: speed; easing.type: curve } }
    Behavior on rail { ColorAnimation { duration: speed; easing.type: curve } }
}
