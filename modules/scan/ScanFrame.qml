// ScanFrame.qml — one window as the scanner marks it: where it is and what its program costs, on the window itself.
// "hud" (MAXIMALIST): a faint outline, corner marks, and a tag above it with the name, the process, processor, memory,
// connections and time running; the window that costs most gets the critical ink and a TARGET block. "inspector"
// (SLAB WORKSPACE): a dashed outline and a small grey label; the chosen window's outline marches.
import QtQuick
import QtQuick.Shapes
import qs.config
import qs.services
import qs.components

Item {
    id: f
    property var win
    property bool hud: true
    property bool hot: false
    property int stack: 0               // how many windows before this one have their tag at the same place
    readonly property bool chosen: Scan.target !== "" && Scan.target === win.id
    readonly property bool heavy: Scan.heavy(win)
    readonly property color ink: heavy ? Theme.critical : hud ? Theme.markInk : Theme.fg
    readonly property real arm: Math.max(8, Math.min(22, width / 4, height / 4))
    readonly property int thick: chosen ? 3 : 2
    x: win.x; y: win.y
    width: Math.max(8, win.w); height: Math.max(8, win.h)

    // ------------------------------------------------------------------------------------------------ hud
    Rectangle {
        visible: f.hud
        anchors.fill: parent
        color: f.hot || f.chosen ? Theme.alpha(f.ink, 0.06) : "transparent"
        border.width: 1
        border.color: Theme.alpha(f.ink, f.chosen ? 0.85 : f.hot ? 0.55 : 0.22)
    }
    Repeater {
        model: f.hud ? 4 : 0
        delegate: Item {
            required property int index
            readonly property bool atRight: index % 2 === 1
            readonly property bool atBottom: index >= 2
            width: f.arm; height: f.arm
            x: atRight ? f.width - width : 0
            y: atBottom ? f.height - height : 0
            Rectangle { width: parent.width; height: f.thick; y: parent.atBottom ? parent.height - height : 0; color: f.ink }
            Rectangle { width: f.thick; height: parent.height; x: parent.atRight ? parent.width - width : 0; color: f.ink }
        }
    }
    Item {                                              // a reticle in the middle of the chosen or the costliest window
        visible: f.hud && (f.chosen || f.heavy) && f.width > 80 && f.height > 80
        anchors.centerIn: parent
        width: 22; height: 22
        Rectangle { anchors.centerIn: parent; width: parent.width; height: 1; color: Theme.alpha(f.ink, 0.8) }
        Rectangle { anchors.centerIn: parent; width: 1; height: parent.height; color: Theme.alpha(f.ink, 0.8) }
        Rectangle { anchors.centerIn: parent; width: 10; height: 10; radius: 5; color: "transparent"; border.width: 1; border.color: f.ink }
    }

    // ------------------------------------------------------------------------------------------------ inspector
    Rectangle {                                         // a light line under the dashes, so they read on any picture
        visible: !f.hud
        anchors.fill: parent
        color: f.hot ? Theme.alpha(Theme.bgAlt, 0.12) : "transparent"
        border.width: 1
        border.color: Theme.alpha(Theme.bgAlt, 0.9)
    }
    Shape {
        visible: !f.hud
        anchors.fill: parent
        ShapePath {
            id: dash
            strokeColor: f.heavy ? Theme.critical : Theme.fg
            strokeWidth: f.chosen ? 2 : 1
            strokeStyle: ShapePath.DashLine
            dashPattern: [3, 3]
            fillColor: "transparent"
            startX: 0.5; startY: 0.5
            PathLine { x: f.width - 0.5; y: 0.5 }
            PathLine { x: f.width - 0.5; y: f.height - 0.5 }
            PathLine { x: 0.5; y: f.height - 0.5 }
            PathLine { x: 0.5; y: 0.5 }
            NumberAnimation on dashOffset {             // the chosen one's outline marches
                running: f.chosen && !f.hud && !Config.reducedMotion
                from: 6; to: 0; duration: 600; loops: Animation.Infinite
            }
        }
    }

    // ------------------------------------------------------------------------------------------------ the tag
    Rectangle {
        id: tag
        visible: f.hud
        readonly property bool above: f.y >= (height + 4) * (f.stack + 1) + 2
        x: above ? 0 : 6
        y: above ? -(height + 4) * (f.stack + 1) : 6 + (height + 4) * f.stack
        width: tagText.implicitWidth + 18
        height: tagText.implicitHeight + 8
        color: Theme.alpha(Theme.bg, 0.92)
        border.width: 1
        border.color: Theme.alpha(f.ink, f.chosen || f.hot ? 0.9 : 0.45)
        Rectangle { width: 3; height: parent.height; color: f.ink }
        Column {
            id: tagText
            x: 11; y: 4
            spacing: 1
            Row {
                spacing: 6
                Rectangle {
                    visible: f.heavy
                    width: targetWord.implicitWidth + 8; height: targetWord.implicitHeight
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.critical
                    Txt { id: targetWord; anchors.centerIn: parent; text: "TARGET"; color: Theme.bg; font.bold: true; font.family: Theme.terminalFont; font.pixelSize: Theme.fontSmall - 1 }
                }
                Txt { text: Scan.appName(f.win.app).toUpperCase(); color: f.ink; font.bold: true; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontSmall + 1 }
                Txt { visible: f.win.pid > 0; text: "PID " + f.win.pid + (f.win.procs > 1 ? " +" + (f.win.procs - 1) : ""); color: Theme.fgDim; font.family: Theme.terminalFont; font.pixelSize: Theme.fontSmall - 1; anchors.verticalCenter: parent.verticalCenter }
            }
            Txt {
                text: "CPU " + Scan.percent(f.win.cpu) + "   MEM " + Scan.size(f.win.mem) + "   NET " + f.win.conns + "   UP " + Scan.age(f.win.up).toUpperCase()
                color: Theme.fg; font.family: Theme.terminalFont; font.pixelSize: Theme.fontSmall - 1
            }
            Txt {
                visible: f.hot || f.chosen
                width: Math.min(implicitWidth, 420)
                text: f.win.title; elide: Text.ElideRight
                color: Theme.fgDim; font.pixelSize: Theme.fontSmall - 1
            }
        }
    }
    Rectangle {
        id: label
        visible: !f.hud
        readonly property bool inverse: f.chosen || f.heavy
        readonly property bool above: f.y >= (height + 3) * (f.stack + 1) + 2
        x: above ? 0 : 5
        y: above ? -(height + 3) * (f.stack + 1) : 5 + (height + 3) * f.stack
        width: labelRow.implicitWidth + 14
        height: labelRow.implicitHeight + 6
        color: inverse ? Theme.fg : Theme.panel
        border.width: 1
        border.color: Theme.line
        Rectangle { visible: !label.inverse; x: 1; y: 1; width: parent.width - 2; height: 1; color: Theme.bevelLight }
        Rectangle { visible: !label.inverse; x: 1; y: 1; width: 1; height: parent.height - 2; color: Theme.bevelLight }
        Row {
            id: labelRow
            x: 7; y: 3
            spacing: 6
            Rectangle { visible: f.heavy; width: 7; height: 7; radius: 4; color: Theme.critical; anchors.verticalCenter: parent.verticalCenter }
            Txt { text: Scan.appName(f.win.app); font.family: Theme.fontDisplay; font.bold: true; font.pixelSize: Theme.fontSmall; color: label.inverse ? Theme.bgAlt : Theme.fg }
            Txt { text: Scan.percent(f.win.cpu) + "  " + Scan.size(f.win.mem); font.family: Theme.fontDisplay; font.pixelSize: Theme.fontSmall; color: label.inverse ? Theme.bgAlt : Theme.fgDim }
        }
    }
}
