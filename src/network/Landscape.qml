import QtQuick
import QtQuick.Shapes

Rectangle {
    id:scene
    required property var t
    readonly property bool dusk:t.dark
    color:dusk ? "#0F3033" : "#135747"
    clip:true
    readonly property real ratio:Math.min(width/420,height/610)
    Column {
        y:Math.round(Math.max(32,(scene.height-height)*0.26))
        anchors.horizontalCenter:parent.horizontalCenter
        spacing:14
        Brand {
            t:scene.t
            anchors.horizontalCenter:parent.horizontalCenter
            width:Math.round(Math.max(50,Math.min(84,scene.ratio*74))); height:width
        }
        Text {
            text:"CipherChat"
            anchors.horizontalCenter:parent.horizontalCenter
            font.family:"Segoe UI"; font.weight:Font.DemiBold
            font.pixelSize:Math.round(Math.max(25,Math.min(40,scene.ratio*34)))
            color:"#edfff6"
        }
    }
    Item {
        width:480; height:373
        anchors.horizontalCenter:parent.horizontalCenter; anchors.bottom:parent.bottom
        transformOrigin:Item.Bottom
        scale:Math.min(scene.height*0.61/height,Math.max(scene.height*0.46/height,scene.width/width))
        Rectangle {
            objectName:"summitLight"
            x:299; y:91; width:80; height:80; radius:40; antialiasing:true
            color:scene.dusk ? "#C6E9D8" : "#d5f3d6"
        }
        Shape {
            preferredRendererType:Shape.CurveRenderer
            ShapePath {
                strokeColor:scene.dusk ? "#87B9AA" : "#8bd2bc"; strokeWidth:1.6; fillColor:"transparent"; capStyle:ShapePath.RoundCap
                PathSvg { path:scene.dusk ? "M115 82h7m-3.5-4v8M67 113h1M165 112h1M84 51h1M256 117h2M360 44h1M420 76h5m-2.5-3v6M306 59h1M286 89h1M216 78h4m-2-2v4" :
                               "M93 68q8-1 12 5 2-7 10-8M132 52q6-1 9 4 2-5 7-6M217 93q5 0 8 4 2-6 8-6" }
            }
            ShapePath {
                strokeColor:"transparent"; fillColor:scene.dusk ? "#416F69" : "#5eaa90"
                PathSvg { path:"M-240 172L24 152 46 166 81 138Q91 130 104 135L158 161 191 149 219 159 271 130 288 140 304 136 348 168 408 121 452 148 500 120 720 156V390H-240Z" }
            }
            ShapePath {
                strokeColor:"transparent"; fillColor:scene.dusk ? "#2E5F5C" : "#388471"
                PathSvg { path:"M-240 162L7 101 85 159 102 156 151 188 217 159 295 201 369 162 392 165 452 126 493 136 720 101V390H-240Z" }
            }
            ShapePath {
                strokeColor:"transparent"; fillColor:scene.dusk ? "#23514D" : "#246b5c"
                PathSvg { path:"M-240 149L62 211Q140 184 183 198L220 211Q280 179 310 188L364 211 414 203 590 130 720 180V390H-240Z" }
            }
            ShapePath {
                strokeColor:"transparent"; fillColor:scene.dusk ? "#3E806F" : "#6cb59d"
                PathSvg { path:"M-240 219H720V380H-240Z" }
            }
            ShapePath {
                strokeColor:scene.dusk ? "#90C7B2" : "#bee8c7"; strokeWidth:2.4; capStyle:ShapePath.RoundCap
                PathSvg { path:"M325 224h33M318 231h27m8 0h11M332 239h29M313 247h22m8 0h18M327 257h18m11 0h22M308 269h39M340 278h20" }
            }
            ShapePath {
                strokeColor:"transparent"; fillColor:scene.dusk ? "#15433D" : "#195646"
                PathSvg { path:"M-240 174L38 156Q83 218 180 228L222 236 76 241 177 248 275 253Q214 267 173 294L-240 353Z M720 80L435 216Q413 223 384 225L720 234Z" }
            }
            ShapePath {
                strokeColor:"transparent"; fillColor:scene.dusk ? "#10352F" : "#0f4137"
                PathSvg { path:"M-240 180L28 213Q89 260 133 260L245 284Q195 306 74 375H-240Z M720 200Q467 211 420 255T272 307Q211 323 111 377H720Z" }
            }
            ShapePath {
                strokeColor:"transparent"; fillColor:scene.dusk ? "#0B2827" : "#0a372f"
                PathSvg { path:"M-240 198L40 283 109 301 245 375H-240Z M726 246L495 277 385 302 270 344 196 374H726Z" }
            }
        }
        Repeater {
            model:[[9,200,1.4],[40,238,0.95],[54,254,1.3],[74,272,0.82],[107,288,0.57],
                   [405,293,0.82],[431,277,1.32],[451,280,1.05],[477,271,1.65]]
            delegate:Shape {
                required property var modelData
                x:modelData[0]-19; y:modelData[1]-64; width:38; height:70
                transformOrigin:Item.Bottom; scale:modelData[2]
                preferredRendererType:Shape.CurveRenderer
                ShapePath {
                    strokeColor:"transparent"; fillColor:scene.dusk ? "#0B2827" : "#0a372f"
                    PathSvg { path:"M19 0L9 26 14 24 4 43 10 41 0 61 17 58V130H21V58L38 61 28 41 34 43 24 24 29 26Z" }
                }
            }
        }
    }
}
