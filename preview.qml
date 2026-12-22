// Standalone, opt-in. Run qs -p preview.qml on the real desktop. No shell services or settings writes.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.components
import qs.modules.bar

ShellRoot {
    PanelWindow {
        id: preview
        anchors { top: true; bottom: true; left: true; right: true }
        color: "transparent"
        exclusionMode: ExclusionMode.Ignore
        WlrLayershell.layer: WlrLayer.Overlay
        WlrLayershell.namespace: "zoria-visual-preview"
        WlrLayershell.keyboardFocus: WlrKeyboardFocus.Exclusive
        property int mode: 1
        property real progress: 0
        readonly property string mono: "BlexMono Nerd Font"
        readonly property color ink: mode === 1 ? "#e5e4d8" : mode === 2 ? "#ffb252" : "#b6c8ed"
        function select(n) {
            mode = n
            replay.stop()
            progress = 0
            if (n < 4) replay.start()
            idle.restart()
        }
        Component.onCompleted: {
            // Local to the preview process. Clock and Ornament are the real bar components.
            Config.clockFormat = "HH:mm"
            Config.clockDateFormat = ""
            Config.barStyle = "plasma"
            Theme.fontDisplay = "Cormorant SC"
            Theme.fg = "#f4ecd8"
            keys.forceActiveFocus()
            select(Quickshell.env("ZORIA_PREVIEW") === "type" ? 5 : 1)
        }
        Timer { id: idle; interval: 45000; onTriggered: Qt.quit() }
        NumberAnimation {
            id: replay
            target: preview
            property: "progress"
            from: 0; to: 1; duration: 2850
        }
        Item {
            id: keys
            anchors.fill: parent
            focus: true
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Escape) Qt.quit()
                else if (event.key >= Qt.Key_1 && event.key <= Qt.Key_5) preview.select(event.key - Qt.Key_0)
                else if (event.key === Qt.Key_Space) preview.select(preview.mode)
                else if (event.key === Qt.Key_Right) preview.select(preview.mode % 5 + 1)
                else if (event.key === Qt.Key_Left) preview.select((preview.mode + 3) % 5 + 1)
            }
        }
        MouseArea { anchors.fill: parent; onClicked: Qt.quit() }
        Rectangle {
            anchors.fill: parent
            visible: preview.mode < 4 && opacity > 0
            opacity: Math.min(1, (1 - preview.progress) * 5)
            color: preview.mode === 2 ? "#100b05" : preview.mode === 3 ? "#0b1325" : "#0e0e0f"
            Item {
                anchors.centerIn: parent
                width: 720; height: 330
                scale: Math.min(1, parent.width / 780, parent.height / 500)
                visible: preview.mode === 1
                Rectangle { width: 14; height: 36; color: "#d6261e"; y: 8 }
                Text { x: 30; text: "ZORIA   /   ATTACHE"; color: preview.ink; font.family: preview.mono; font.pixelSize: 36; font.bold: true }
                Text { anchors.right: parent.right; y: 15; text: "SESSION  01"; color: "#8a98ad"; font.family: preview.mono; font.pixelSize: 18 }
                Rectangle { y: 61; height: 2; width: parent.width; color: "#53585e" }
                Repeater {
                    model: ["Workspace", "Panel", "Applications", "Desktop"]
                    Item {
                        required property int index
                        required property string modelData
                        y: 87 + index * 42; width: 720; height: 35
                        visible: preview.progress > index * 0.13
                        Text { textFormat: Text.PlainText; text: "0" + (index + 1) + "     " + modelData; color: preview.ink; font.family: preview.mono; font.pixelSize: 21 }
                        Text { anchors.right: parent.right; text: preview.progress > parent.index * 0.13 + 0.11 ? "[ OK ]" : "[ .. ]"; color: "#83adff"; font.family: preview.mono; font.pixelSize: 21 }
                    }
                }
                Repeater {
                    model: 60
                    Rectangle {
                        required property int index
                        x: index * 12; y: 280; width: 9; height: 19
                        color: index < preview.progress * 90 ? "#2c69d0" : "#262629"
                    }
                }
            }
            Column {
                anchors.centerIn: parent
                visible: preview.mode === 2
                spacing: 16
                Text {
                    font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                    anchors.horizontalCenter: parent.horizontalCenter
                    textFormat: Text.PlainText
                    text: "ZORIA".slice(0, Math.floor(preview.progress * 14)) + (preview.progress < 0.44 ? "▌" : "")
                    color: preview.ink; font.pixelSize: 76; font.family: preview.mono; font.bold: true; font.letterSpacing: 10
                }
                Text {
                    font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                    anchors.horizontalCenter: parent.horizontalCenter
                    textFormat: Text.PlainText
                    text: ">  " + ("desktop ready").slice(0, Math.max(0, Math.floor((preview.progress - 0.36) * 46))) + "_"
                    font.family: preview.mono; font.pixelSize: 18; color: preview.ink
                }
            }
            Item {
                anchors.centerIn: parent
                visible: preview.mode === 3
                width: 390; height: 160
                scale: Math.min(1, parent.width / 430)
                Repeater {
                    model: 12
                    Rectangle {
                        required property int index
                        x: 81 + index * 19; width: 13
                        height: Math.max(3, Math.min(78, (preview.progress * 27 - index) * 12))
                        y: 80 - height
                        color: index === 11 ? "#f04b3d" : Qt.tint("#2953a8", Qt.rgba(1, 1, 1, index / 16))
                    }
                }
                Text { y: 99; anchors.horizontalCenter: parent.horizontalCenter; text: "Z A I A C"; font.family: preview.mono; font.pixelSize: 25; font.bold: true; color: "#eef3ff" }
            }
        }

        Rectangle {
            visible: preview.mode === 5
            anchors.centerIn: parent
            width: 580; height: 384; radius: 8
            scale: Math.min(1, (parent.width - 24) / width, Math.max(0, parent.height - 230) / height)
            color: "#161120"; border.color: "#675384"
            Column {
                anchors.centerIn: parent
                spacing: 16
                Repeater {
                    model: ["Cormorant Garamond", "IBM Plex Serif", "Noto Serif"]
                    Column {
                        required property string modelData
                        required property int index
                        width: 520
                        spacing: 4
                        Text {
                            textFormat: Text.PlainText
                            text: parent.modelData + (parent.index === 0 ? "   ·   obecny" : "")
                                  + (Qt.fontFamilies().indexOf(parent.modelData) < 0 ? "   ·   brak fontu" : "")
                            color: "#e6b84d"; font.family: preview.mono; font.pixelSize: 13
                        }
                        Text {
                            text: "Łączyno   /   Środa, 9 grudnia"; color: "#f4ecd8"
                            font.family: parent.modelData; font.pixelSize: 21
                        }
                        Text {
                            text: "Zażółć gęślą jaźń.  0123456789   ·   0O  1Il"; color: "#f4ecd8"
                            font.family: parent.modelData; font.pixelSize: 16
                        }
                        Text {
                            text: "Pokaż szczegóły     Ustawienia     Dźwięk     Sieć     Wyłącz"; color: "#cdbed9"
                            font.family: parent.modelData; font.pixelSize: 14
                        }
                    }
                }
            }
        }

        // A temporary clock island at the top centre, leaving the rest of the user's desktop in view.
        Rectangle {
            visible: preview.mode >= 4
            anchors.horizontalCenter: parent.horizontalCenter
            y: 6
            width: dial.width + 24; height: 38
            color: "#120d1d"; radius: 5; border.color: "#675384"
            Row {
                id: dial
                anchors.centerIn: parent
                spacing: 8
                Ornament { kind: "wonderland"; gold: "#e6b84d"; anchors.verticalCenter: parent.verticalCenter }
                Clock { id: clock; width: implicitWidth; height: 38; availableHeight: 38 }
                Canvas {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 23; height: 23
                    // Approximation from the 2000-01-06 new moon and the mean synodic month.
                    readonly property real phase: ((clock.now.getTime() - Date.UTC(2000,0,6,18,14)) / 86400000 / 29.53059) % 1
                    onPhaseChanged: requestPaint()
                    onPaint: {
                        const ctx = getContext("2d"), r = 10, c = 11.5
                        ctx.clearRect(0, 0, width, height)
                        ctx.beginPath(); ctx.arc(c,c,r,0,2*Math.PI)
                        ctx.fillStyle = "#342340"; ctx.fill()
                        ctx.strokeStyle = "#e6b84d"; ctx.lineWidth = 0.9; ctx.stroke()
                        const side = phase < 0.5 ? 1 : -1
                        ctx.beginPath()
                        for (let i=0; i<=80; ++i) {
                            const a = Math.PI*i/80
                            ctx.lineTo(c + side*r*Math.sin(a), c - r*Math.cos(a))
                        }
                        for (let i=80; i>=0; --i) {
                            const a = Math.PI*i/80
                            ctx.lineTo(c + side*r*Math.sin(a)*Math.cos(2*Math.PI*phase), c - r*Math.cos(a))
                        }
                        ctx.closePath(); ctx.fillStyle = "#f4ecd8"; ctx.fill()
                    }
                }
                Ornament { kind: "wonderland"; gold: "#e6b84d"; mirror: true; anchors.verticalCenter: parent.verticalCenter }
            }
        }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 65
            width: controls.width + 20; height: 48; radius: 6
            scale: Math.min(1, (parent.width - 18) / width)
            color: "#f0141417"; border.color: "#58585e"
            Row {
                id: controls
                anchors.centerIn: parent
                spacing: 4
                Repeater {
                    model: ["1  POST", "2  AMBER", "3  BARS", "4  MOON", "5  TYPE", "SPACE  REPLAY", "ESC  EXIT"]
                    Rectangle {
                        required property int index
                        required property string modelData
                        width: caption.width + 18; height: 30; radius: 3
                        color: preview.mode === index+1 ? "#2c69d0" : hit.containsMouse ? "#454549" : "transparent"
                        Text { id: caption; anchors.centerIn: parent; textFormat: Text.PlainText; text: parent.modelData; color: "#efefec"; font.family: preview.mono; font.pixelSize: 14 }
                        MouseArea {
                            id: hit
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: parent.index === 6 ? Qt.quit() : preview.select(parent.index === 5 ? preview.mode : parent.index+1)
                        }
                    }
                }
            }
        }
    }
}
