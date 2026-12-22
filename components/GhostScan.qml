// GhostScan.qml — GHOST's identity scan, drawn on the shell's own lock screen (modules/lock/LockScreen.qml, PRESETS D44):
// your picture (services/Avatar.qml) in a bracketed frame, a beam sweeping it, who you are, readouts and the passphrase
// field. Without a picture it is a head as a cloud of points, with landmarks.
// It is theatre and says so (SENSOR none, MODE passphrase): the password unlocks (services/ShellLock.qml). The beam runs
// faster while typing and fast while PAM checks; NO MATCH flashes the head in the critical ink; IDENTITY CONFIRMED lights
// it all and fades to black before the desktop shows. With reduced motion the beam stands still and nothing flashes.
// Laid out on a 640 x 360 plan: u() turns a measure of it into whole pixels of the screen. Nothing is drawn small and
// made larger, which tore the letters apart. The corner marks and the top line keep to the screen's own edges.
import QtQuick
import QtQuick.Window
import qs.config
import qs.services

Item {
    id: root
    readonly property real k: Math.min(width / 640, height / 360)
    function u(n) { return Math.round(n * k) }
    readonly property bool pictured: picture.status === Image.Ready
    readonly property var facts: [["SUBJECT", Avatar.realName || Avatar.user || "?"], ["LOGIN", Avatar.realName !== "" ? Avatar.user : ""], ["HOST", Avatar.host],
        ["SENSOR", "none"], ["MODE", "passphrase"],
        ["LOCKED", ShellLock.lockedAt > 0 ? Qt.formatDateTime(new Date(ShellLock.lockedAt), "HH:mm") : "--:--"]].filter(f => f[1] !== "")
    readonly property bool still: Config.reducedMotion
    readonly property string phase: ShellLock.phase
    property real sweep: 0.5                       // where the beam is, 0 at the top of the frame, 1 at the bottom
    readonly property real beamY: 70 + sweep * 168
    property bool flash: false
    property var hex: ["", "", "", "", "", "", ""]
    property string now: ""
    readonly property color ink: Theme.fg
    readonly property color dim: Theme.fgDim
    readonly property color faint: Theme.fgFaint
    readonly property color bad: Theme.critical

    focus: true
    Keys.onPressed: ev => {
        if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) ShellLock.submit()
        else if (ev.key === Qt.Key_Backspace) ShellLock.backspace()
        else if (ev.key === Qt.Key_Escape || (ev.key === Qt.Key_U && (ev.modifiers & Qt.ControlModifier))) ShellLock.clearEntry()
        else if (ev.text !== "" && !(ev.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) && ev.text.charCodeAt(0) >= 32) ShellLock.type(ev.text)
        ev.accepted = true
    }

    // the head: a contour, shoulders, a sparse face, a mouth line; always the same points (a seeded generator)
    readonly property var points: {
        const p = []
        let seed = 7
        const rnd = () => { seed = (seed * 1103515245 + 12345) % 2147483648; return seed / 2147483648 }
        for (let a = 0; a < Math.PI * 2; a += 0.13) p.push([320 + 46 * Math.cos(a), 140 + 58 * Math.sin(a)])
        for (let a = 0.15; a < Math.PI - 0.15; a += 0.1) p.push([320 - 78 * Math.cos(a), 236 - 30 * Math.sin(a)])
        for (let y = 96; y < 196; y += 9)
            for (let x = 284; x < 358; x += 9) {
                const dx = (x - 320) / 42, dy = (y - 140) / 54
                if (dx * dx + dy * dy < 0.8 && rnd() < 0.5) p.push([x, y])
            }
        for (let x = 306; x < 336; x += 5) p.push([x, 206])
        return p
    }
    readonly property var landmarks: [[302, 128], [338, 128], [320, 152], [320, 170]]

    FrameAnimation {
        running: !root.still && ShellLock.locked
        onTriggered: root.sweep = (root.sweep + frameTime * (root.phase === "check" ? 2.6 : root.phase === "typing" ? 0.9 : 0.45)) % 1
    }
    Timer {
        running: !root.still && ShellLock.locked
        interval: 70
        repeat: true
        onTriggered: {
            const h = () => Math.floor(Math.random() * 65536).toString(16).padStart(4, "0").toUpperCase()
            root.hex = root.hex.map(() => h() + " " + h() + " " + h())
        }
    }
    Timer {
        running: ShellLock.locked
        interval: 1000
        repeat: true
        triggeredOnStart: true
        onTriggered: root.now = Qt.formatDateTime(new Date(), Config.clockFormat || "HH:mm") + "|" + Qt.formatDateTime(new Date(), "ddd dd MMM").toUpperCase()
    }
    Timer {                                        // NO MATCH: the head blinks red four times
        id: blink
        property int left: 0
        interval: 60
        repeat: true
        onTriggered: { root.flash = !root.flash; if (--left <= 0) { stop(); root.flash = false } }
    }
    onPhaseChanged: {
        if (phase === "fail" && !still) { blink.left = 8; blink.restart() }
        if (phase !== "ok") fade.opacity = 0     // the next lock starts clear
    }

    Rectangle { anchors.fill: parent; color: Theme.bg }

    // the screen's corners and its top line
    Repeater {
        model: [[0, 0], [1, 0], [1, 1], [0, 1]]
        Item {
            required property var modelData
            readonly property real m: root.u(12)
            readonly property real len: root.u(18)
            x: modelData[0] ? root.width - m - len : m
            y: modelData[1] ? root.height - m - len : m
            width: len; height: len
            Rectangle { width: parent.width; height: Math.max(2, root.u(1)); color: Theme.markInk; y: parent.modelData[1] ? parent.height - height : 0 }
            Rectangle { height: parent.height; width: Math.max(2, root.u(1)); color: Theme.markInk; x: parent.modelData[0] ? parent.width - width : 0 }
        }
    }
    Text {
        x: root.u(40); y: root.u(24)
        text: "ZORIA // SESSION LOCKED"
        color: root.dim; font.family: Theme.font; font.pixelSize: root.u(7.5); font.letterSpacing: 1
    }
    Column {
        anchors.right: parent.right; anchors.rightMargin: root.u(40); y: root.u(20)
        Text { anchors.right: parent.right; textFormat: Text.PlainText; text: root.now.split("|")[0]; color: root.ink; font.family: Theme.fontDisplay; font.pixelSize: root.u(13) }
        Text { anchors.right: parent.right; textFormat: Text.PlainText; text: root.now.split("|")[1] || ""; color: root.dim; font.family: Theme.font; font.pixelSize: root.u(7.5) }
        Text { anchors.right: parent.right; visible: text !== ""; textFormat: Text.PlainText; text: Duties.todayLine.toUpperCase(); color: root.ink; font.family: Theme.font; font.pixelSize: root.u(7.5); topPadding: root.u(3) }
    }

    // the plan, centred
    Item {
        id: plan
        width: root.u(640); height: root.u(360)
        x: Math.round((root.width - width) / 2)
        y: Math.round((root.height - height) / 2)
        readonly property int line: Math.max(1, root.u(1))
        readonly property int stroke: Math.max(1, root.u(1.5))

        Repeater {                                 // the frame's corners
            model: [[230, 64, 1, 1], [410, 64, -1, 1], [410, 244, -1, -1], [230, 244, 1, -1]]
            Item {
                id: corner
                required property var modelData
                readonly property int arm: root.u(12)
                x: root.u(modelData[0]) - (modelData[2] > 0 ? 0 : arm)
                y: root.u(modelData[1]) - (modelData[3] > 0 ? 0 : arm)
                width: arm; height: arm
                Rectangle { y: corner.modelData[3] > 0 ? 0 : corner.arm - height; width: corner.arm; height: plan.stroke; color: root.ink }
                Rectangle { x: corner.modelData[2] > 0 ? 0 : corner.arm - width; width: plan.stroke; height: corner.arm; color: root.ink }
            }
        }

        // you: the picture dim, bright where the beam passes; all of it lit once the passphrase is right
        Item {
            id: portrait
            visible: root.pictured
            readonly property int cell: Math.max(1, Math.floor(root.k / 1.5))      // a scan line, in pixels
            readonly property int rows: Math.floor(root.u(168) / cell)
            x: root.u(320) - Math.round(width / 2); y: root.u(70)
            width: rows * cell; height: width
            Image {
                id: picture
                anchors.fill: parent
                source: Avatar.source
                sourceSize: Qt.size(Math.max(1, Math.round(width * Screen.devicePixelRatio)), Math.max(1, Math.round(height * Screen.devicePixelRatio)))
                fillMode: Image.PreserveAspectCrop
                autoTransform: true
                asynchronous: true
            }
            ShaderEffectSource { id: seen; sourceItem: picture; hideSource: true; visible: false }
            component Scan: ShaderEffect {
                width: portrait.width; height: portrait.height
                property var source: seen
                property color ink
                property color faint: ink
                property real cells: portrait.rows
                property real beam: -1
                property real flip: Theme.fg.hslLightness < 0.5 ? 1 : 0
                fragmentShader: "portrait-scan.frag.qsb"
            }
            Scan { ink: root.flash ? root.bad : root.phase === "ok" ? root.ink : root.dim }
            Item {
                visible: beam.visible
                clip: true
                y: beam.y - portrait.y - height + plan.stroke
                width: parent.width; height: root.u(16)
                Scan { y: -parent.y; ink: root.ink }
            }
        }

        // nobody's picture: the head
        Repeater {
            model: root.pictured ? [] : root.points
            Rectangle {
                required property var modelData
                x: root.u(modelData[0] - 1); y: root.u(modelData[1] - 1); width: Math.max(1, root.u(2)); height: width
                color: root.flash ? root.bad
                     : root.phase === "ok" ? root.ink
                     : root.phase !== "fail" && Math.abs(modelData[1] - root.beamY) < 7 ? root.ink
                     : root.phase === "check" ? root.dim : root.faint
            }
        }
        Repeater {
            model: root.pictured ? [] : root.landmarks
            Item {
                id: mark
                required property var modelData
                readonly property int half: root.u(5)
                readonly property color c: root.phase === "check" || root.phase === "ok" ? root.ink
                    : root.phase !== "fail" && modelData[1] < root.beamY ? root.dim : root.faint
                x: root.u(modelData[0]) - half; y: root.u(modelData[1]) - half
                Rectangle { y: mark.half; width: 2 * mark.half + plan.line; height: plan.line; color: mark.c }
                Rectangle { x: mark.half; width: plan.line; height: 2 * mark.half + plan.line; color: mark.c }
            }
        }
        Item {                                     // the beam and its two fading traces
            id: beam
            visible: ShellLock.locked && root.phase !== "fail" && root.phase !== "ok"
            x: root.u(232); y: root.u(root.beamY)
            Rectangle { width: root.u(176); height: plan.stroke; color: root.ink }
            Rectangle { y: -root.u(4); width: root.u(176); height: plan.line; color: root.faint }
            Rectangle { y: -root.u(8); width: root.u(176); height: plan.line; color: Theme.lineDim }
        }

        Column {                                   // what it knows
            x: root.u(40); y: root.u(101)
            spacing: root.u(7)
            Repeater {
                model: root.facts
                Row {
                    id: fact
                    required property var modelData
                    Text {
                        width: root.u(56)
                        textFormat: Text.PlainText
                        text: fact.modelData[0]
                        color: root.dim
                        font.family: Theme.font; font.pixelSize: root.u(9)
                    }
                    Text {
                        width: root.u(122)               // up to the frame
                        textFormat: Text.PlainText
                        text: fact.modelData[1]
                        color: root.ink
                        elide: Text.ElideRight
                        font.family: Theme.font; font.pixelSize: root.u(9)
                    }
                }
            }
        }
        Column {                                   // and what it pretends to compute
            x: root.u(458); y: root.u(92); spacing: root.u(4.5)
            Repeater {
                model: root.hex
                Text {
                    required property var modelData
                    required property int index
                    textFormat: Text.PlainText
                    text: modelData
                    color: root.phase === "check" && index % 2 === 0 ? root.dim : root.faint
                    font.family: Theme.font; font.pixelSize: root.u(9)
                }
            }
        }

        Rectangle {                                // the passphrase
            x: root.u(210); y: root.u(266); width: root.u(220); height: root.u(30)
            color: "transparent"
            border.width: plan.line
            border.color: root.phase === "fail" ? root.bad : root.phase === "check" ? root.dim : root.ink
            Text {
                x: root.u(10); anchors.verticalCenter: parent.verticalCenter
                text: "PASSPHRASE ▸"
                color: root.dim; font.family: Theme.font; font.pixelSize: root.u(9)
            }
            Text {
                font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                x: root.u(102); anchors.verticalCenter: parent.verticalCenter
                textFormat: Text.PlainText
                text: "•".repeat(Math.min(ShellLock.entry.length, 14))
                color: root.ink; font.family: Theme.font; font.pixelSize: root.u(11)
            }
        }
        Text {
            width: plan.width; y: root.u(309)
            horizontalAlignment: Text.AlignHCenter
            textFormat: Text.PlainText
            text: ({ idle: "AWAITING KEY", typing: "KEY ENTRY", check: "CROSS-CHECKING…",
                     fail: "NO MATCH · ATTEMPT " + ShellLock.attempts, ok: "IDENTITY CONFIRMED" })[root.phase] || ""
            color: root.phase === "fail" ? root.bad : root.phase === "ok" || root.phase === "check" ? root.ink : root.dim
            font.family: Theme.font; font.pixelSize: root.u(9); font.letterSpacing: root.u(2)
        }
        Text {                                     // PAM's own words (a locked account), when it has any
            x: root.u(60); width: root.u(520); y: root.u(326)
            visible: ShellLock.message !== ""
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: ShellLock.message
            color: root.bad; font.family: Theme.font; font.pixelSize: root.u(8)
        }
    }

    Rectangle {                                    // IDENTITY CONFIRMED, then black, then the desktop
        id: fade
        anchors.fill: parent
        color: Theme.bg
        opacity: 0
        SequentialAnimation on opacity {
            running: root.phase === "ok" && !root.still
            PauseAnimation { duration: 150 }
            NumberAnimation { to: 1; duration: 350 }
        }
    }
}
