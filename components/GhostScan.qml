// GhostScan.qml — GHOST's identity scan, drawn on the shell's own lock screen (modules/lock/LockScreen.qml, PRESETS D44):
// a head as a cloud of points in a bracketed frame, a beam sweeping it, landmarks, readouts and the passphrase field.
// It is theatre and says so (SENSOR none, MODE passphrase): the password unlocks (services/ShellLock.qml). The beam runs
// faster while typing and fast while PAM checks; NO MATCH flashes the head in the critical ink; IDENTITY CONFIRMED lights
// it all and fades to black before the desktop shows. With reduced motion the beam stands still and nothing flashes.
// Laid out on a 640 x 360 plan scaled to the screen; the corner marks and the top line keep to the screen's own edges.
import QtQuick
import Quickshell
import qs.config
import qs.services

Item {
    id: root
    readonly property real k: Math.min(width / 640, height / 360)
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
            readonly property real m: 12 * root.k
            readonly property real len: 18 * root.k
            x: modelData[0] ? root.width - m - len : m
            y: modelData[1] ? root.height - m - len : m
            width: len; height: len
            Rectangle { width: parent.width; height: Math.max(2, root.k); color: Theme.markInk; y: parent.modelData[1] ? parent.height - height : 0 }
            Rectangle { height: parent.height; width: Math.max(2, root.k); color: Theme.markInk; x: parent.modelData[0] ? parent.width - width : 0 }
        }
    }
    Text {
        x: 40 * root.k; y: 24 * root.k
        text: "ZORIA // SESSION LOCKED"
        color: root.dim; font.family: Theme.font; font.pixelSize: 7.5 * root.k; font.letterSpacing: 1
    }
    Column {
        anchors.right: parent.right; anchors.rightMargin: 40 * root.k; y: 20 * root.k
        Text { anchors.right: parent.right; textFormat: Text.PlainText; text: root.now.split("|")[0]; color: root.ink; font.family: Theme.fontDisplay; font.pixelSize: 13 * root.k }
        Text { anchors.right: parent.right; textFormat: Text.PlainText; text: root.now.split("|")[1] || ""; color: root.dim; font.family: Theme.font; font.pixelSize: 7.5 * root.k }
        Text { anchors.right: parent.right; visible: text !== ""; textFormat: Text.PlainText; text: Duties.todayLine.toUpperCase(); color: root.ink; font.family: Theme.font; font.pixelSize: 7.5 * root.k; topPadding: 3 * root.k }
    }

    // the plan, centred
    Item {
        id: plan
        width: 640; height: 360
        scale: root.k
        transformOrigin: Item.TopLeft
        x: (root.width - 640 * root.k) / 2
        y: (root.height - 360 * root.k) / 2

        Repeater {                                 // the frame's corners
            model: [[230, 64, 1, 1], [410, 64, -1, 1], [410, 244, -1, -1], [230, 244, 1, -1]]
            Item {
                required property var modelData
                Rectangle { x: parent.modelData[2] > 0 ? parent.modelData[0] : parent.modelData[0] - 12; y: parent.modelData[1] - (parent.modelData[3] > 0 ? 0 : 1.5); width: 12; height: 1.5; color: root.ink }
                Rectangle { x: parent.modelData[0] - (parent.modelData[2] > 0 ? 0 : 1.5); y: parent.modelData[3] > 0 ? parent.modelData[1] : parent.modelData[1] - 12; width: 1.5; height: 12; color: root.ink }
            }
        }
        Repeater {
            model: root.points
            Rectangle {
                required property var modelData
                x: modelData[0] - 1; y: modelData[1] - 1; width: 2; height: 2
                color: root.flash ? root.bad
                     : root.phase === "ok" ? root.ink
                     : root.phase !== "fail" && Math.abs(modelData[1] - root.beamY) < 7 ? root.ink
                     : root.phase === "check" ? root.dim : root.faint
            }
        }
        Repeater {
            model: root.landmarks
            Item {
                required property var modelData
                readonly property color c: root.phase === "check" || root.phase === "ok" ? root.ink
                    : root.phase !== "fail" && modelData[1] < root.beamY ? root.dim : root.faint
                Rectangle { x: parent.modelData[0] - 5; y: parent.modelData[1] - 0.5; width: 10; height: 1; color: parent.c }
                Rectangle { x: parent.modelData[0] - 0.5; y: parent.modelData[1] - 5; width: 1; height: 10; color: parent.c }
            }
        }
        Item {                                     // the beam and its two fading traces
            visible: ShellLock.locked && root.phase !== "fail" && root.phase !== "ok"
            y: root.beamY
            Rectangle { x: 232; y: 0; width: 176; height: 1.5; color: root.ink }
            Rectangle { x: 232; y: -4; width: 176; height: 1; color: root.faint }
            Rectangle { x: 232; y: -8; width: 176; height: 1; color: Theme.lineDim }
        }

        Grid {                                     // what it knows
            x: 40; y: 101
            columns: 2; columnSpacing: 22; rowSpacing: 7
            Repeater {
                model: ["SUBJECT", Quickshell.env("USER") || "?", "SENSOR", "none", "MODE", "passphrase", "LOCKED",
                        ShellLock.lockedAt > 0 ? Qt.formatDateTime(new Date(ShellLock.lockedAt), "HH:mm") : "--:--"]
                Text {
                    required property var modelData
                    required property int index
                    textFormat: Text.PlainText
                    text: modelData
                    color: index % 2 ? root.ink : root.dim
                    font.family: Theme.font; font.pixelSize: 9
                }
            }
        }
        Column {                                   // and what it pretends to compute
            x: 458; y: 92; spacing: 4.5
            Repeater {
                model: root.hex
                Text {
                    required property var modelData
                    required property int index
                    textFormat: Text.PlainText
                    text: modelData
                    color: root.phase === "check" && index % 2 === 0 ? root.dim : root.faint
                    font.family: Theme.font; font.pixelSize: 9
                }
            }
        }

        Rectangle {                                // the passphrase
            x: 210; y: 266; width: 220; height: 30
            color: "transparent"
            border.width: 1
            border.color: root.phase === "fail" ? root.bad : root.phase === "check" ? root.dim : root.ink
            Text {
                x: 10; anchors.verticalCenter: parent.verticalCenter
                text: "PASSPHRASE ▸"
                color: root.dim; font.family: Theme.font; font.pixelSize: 9
            }
            Text {
                font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                x: 102; anchors.verticalCenter: parent.verticalCenter
                textFormat: Text.PlainText
                text: "•".repeat(Math.min(ShellLock.entry.length, 14))
                color: root.ink; font.family: Theme.font; font.pixelSize: 11
            }
        }
        Text {
            x: 0; width: 640; y: 309
            horizontalAlignment: Text.AlignHCenter
            textFormat: Text.PlainText
            text: ({ idle: "AWAITING KEY", typing: "KEY ENTRY", check: "CROSS-CHECKING…",
                     fail: "NO MATCH · ATTEMPT " + ShellLock.attempts, ok: "IDENTITY CONFIRMED" })[root.phase] || ""
            color: root.phase === "fail" ? root.bad : root.phase === "ok" || root.phase === "check" ? root.ink : root.dim
            font.family: Theme.font; font.pixelSize: 9; font.letterSpacing: 2
        }
        Text {                                     // PAM's own words (a locked account), when it has any
            x: 60; width: 520; y: 326
            visible: ShellLock.message !== ""
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            textFormat: Text.PlainText
            text: ShellLock.message
            color: root.bad; font.family: Theme.font; font.pixelSize: 8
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
