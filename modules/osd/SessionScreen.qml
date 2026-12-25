// SessionScreen.qml — the way out, on the whole screen (Super+Escape, `ui:session`): lock, sleep, log out, restart, shut
// down, as five large choices under the hour and your name. It wears the preset (its surfaces, corners and ink come from
// Box and Theme). What cannot be undone asks once more: the first press arms it ("Shut down?") for four seconds, the
// second carries it out. Arrows or Tab move, Enter or Space choose, the letters L S O R P go straight to one, Esc goes
// back (and disarms first). With Config.arcana (VESPER) the five are tarot cards laid out in a row.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    screen: Ui.targetScreen || Quickshell.screens[0]
    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    visible: rev.shown
    WlrLayershell.namespace: "zoria-session"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: Ui.session ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None
    Reveal { id: rev; open: Ui.session; edge: "center" }            // the driver: the room dims, the choices grow in

    readonly property var choices: [
        { key: "lock", label: "Lock", glyph: Theme.gLock, letter: "L", sure: false },
        { key: "sleep", label: "Sleep", glyph: Theme.gSleep, letter: "S", sure: false },
        { key: "logout", label: "Log out", glyph: Theme.gLogout, letter: "O", sure: true },
        { key: "restart", label: "Restart", glyph: Theme.gRestart, letter: "R", sure: true },
        { key: "poweroff", label: "Shut down", glyph: Theme.gPower, letter: "P", sure: true }
    ]
    readonly property var trumps: ({ lock: "hermit", sleep: "moon", logout: "fool", restart: "wheel", poweroff: "death" })
    property int current: 0
    property string armed: ""                       // the choice waiting for its second press
    property date now: new Date()
    // the hour alone: a bar whose clock also says the day (PORCELAIN) has the date in the line below here
    readonly property string hour: Config.clockFormat.replace(/^[dMy .,\/-]+/, "").replace(/[ .,\/-]+[dMy][dMy .,\/-]*$/, "") || "HH:mm"

    function close() { armed = ""; Ui.session = false }
    function run(key) {
        close()
        if (key === "lock") Compositor.lock()
        else if (key === "sleep") Quickshell.execDetached(["systemctl", "suspend"])
        else if (key === "logout") Compositor.logout()
        else if (key === "restart") Quickshell.execDetached(["systemctl", "reboot"])
        else if (key === "poweroff") Quickshell.execDetached(["systemctl", "poweroff"])
    }
    function choose(i) {
        const c = choices[i]
        if (!c) return
        current = i
        if (c.sure && armed !== c.key) { armed = c.key; disarm.restart(); return }
        run(c.key)
    }
    function step(d) { armed = ""; current = (current + d + choices.length) % choices.length }

    onVisibleChanged: if (visible) { current = 0; armed = ""; now = new Date(); keys.forceActiveFocus() }
    Connections { target: Ui; function onSessionChanged() { if (Ui.session) { root.current = 0; root.armed = ""; root.now = new Date(); keys.forceActiveFocus() } } }
    Component.onCompleted: if (visible) keys.forceActiveFocus()
    Timer { id: disarm; interval: 4000; onTriggered: root.armed = "" }
    Timer { interval: 1000; running: root.visible; repeat: true; onTriggered: root.now = new Date() }

    Rectangle {                                     // the room dims behind the choice
        anchors.fill: parent
        opacity: rev.progress
        color: Theme.alpha(Theme.bg, 0.86)
        MouseArea { anchors.fill: parent; onClicked: root.close() }
    }

    Item {
        id: keys
        anchors.fill: parent
        focus: true
        Keys.onPressed: ev => {
            const k = ev.key
            if (k === Qt.Key_Escape) { if (root.armed !== "") root.armed = ""; else root.close() }
            else if (k === Qt.Key_Left || (k === Qt.Key_Tab && (ev.modifiers & Qt.ShiftModifier)) || k === Qt.Key_Backtab) root.step(-1)
            else if (k === Qt.Key_Right || k === Qt.Key_Tab) root.step(1)
            else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Space) root.choose(root.current)
            else {
                const i = root.choices.findIndex(c => c.letter === String(ev.text).toUpperCase())
                if (i < 0) return
                root.choose(i)
            }
            ev.accepted = true
        }
    }

    ColumnLayout {
        anchors.centerIn: parent
        spacing: 28
        opacity: rev.progress
        transform: [ Translate { y: rev.dy + (1 - rev.progress) * (Config.reducedMotion ? 0 : 18) },
                     Scale { origin.x: 0; origin.y: 0; xScale: 1; yScale: 1 } ]
        scale: rev.scale

        ColumnLayout {                              // who and when
            Layout.alignment: Qt.AlignHCenter
            spacing: 6
            AvatarDisc { visible: !Config.arcana; Layout.alignment: Qt.AlignHCenter; size: 72 }
            Text {
                font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                Layout.alignment: Qt.AlignHCenter
                textFormat: Text.PlainText
                text: Config.arcana ? "Draw a card" : Qt.formatDateTime(root.now, root.hour)
                color: Theme.fg
                font.family: Theme.fontDisplay
                font.pixelSize: Config.arcana ? 32 : 56
                font.weight: Config.arcana ? Font.Normal : Theme.tonal ? Font.DemiBold : Font.Normal
            }
            Text {
                font.features: ({ "tnum": 1 })            // digits of one width: numbers that change stay still
                Layout.alignment: Qt.AlignHCenter
                textFormat: Text.PlainText
                text: (Config.arcana ? Qt.formatDateTime(root.now, root.hour) + "  ·  " : "") + Theme.say(Qt.formatDateTime(root.now, "dddd, d MMMM")) + (Avatar.name !== "" ? "  ·  " + Avatar.name : "")
                color: Theme.fgDim
                font.family: Theme.font
                font.pixelSize: Theme.fontNormal
            }
        }

        RowLayout {                                 // the spread (VESPER)
            visible: Config.arcana
            Layout.alignment: Qt.AlignHCenter
            spacing: 22
            Repeater {
                model: Config.arcana ? root.choices : []
                Item {
                    id: drawn
                    required property var modelData
                    required property int index
                    readonly property bool focused: root.current === index
                    readonly property bool isArmed: root.armed === modelData.key
                    readonly property real size: Math.min(1, root.height / 640, root.width / 1000)
                    Layout.preferredWidth: Math.round(164 * size)
                    Layout.preferredHeight: Math.round(288 * size) + 60
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.label
                    ArcanaCard {
                        id: trump
                        width: parent.width
                        height: Math.round(288 * drawn.size)
                        y: drawn.focused ? 0 : 16
                        Behavior on y { enabled: !Config.reducedMotion; NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                        card: root.trumps[drawn.modelData.key]
                        chosen: drawn.focused
                        alarm: drawn.isArmed
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.top: trump.bottom
                        anchors.topMargin: 12
                        textFormat: Text.PlainText
                        text: drawn.modelData.label + (drawn.isArmed ? "?" : "")
                        color: drawn.isArmed ? Theme.critical : drawn.focused ? Theme.fg : Theme.fgDim
                        font.family: Theme.fontDisplay
                        font.pixelSize: 19
                    }
                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onEntered: if (root.armed === "") root.current = drawn.index
                        onClicked: root.choose(drawn.index)
                    }
                }
            }
        }

        RowLayout {
            visible: !Config.arcana
            Layout.alignment: Qt.AlignHCenter
            spacing: 14
            Repeater {
                model: Config.arcana ? [] : root.choices
                Box {
                    id: tile
                    required property var modelData
                    required property int index
                    readonly property bool focused: root.current === index
                    readonly property bool isArmed: root.armed === modelData.key
                    Layout.preferredWidth: 132
                    Layout.preferredHeight: 132
                    ceremonial: focused
                    brackets: focused && !Theme.tonal
                    color: isArmed ? Theme.alpha(Theme.critical, 0.22)
                        : focused ? (Theme.tonal ? Theme.accentSoft : Theme.bgRaised)
                        : tileMouse.containsMouse ? Theme.bgRaised : Theme.surface
                    border.color: isArmed ? Theme.critical : focused ? Theme.accent : Theme.lineDim
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData.label

                    ColumnLayout {
                        anchors.centerIn: parent
                        spacing: 10
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            textFormat: Text.PlainText
                            text: tile.modelData.glyph
                            color: tile.isArmed ? Theme.critical : tile.focused ? Theme.accentInk : Theme.fg
                            font.family: Theme.font
                            font.pixelSize: 40
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            textFormat: Text.PlainText
                            text: tile.isArmed ? tile.modelData.label + "?" : Theme.say(tile.modelData.label)
                            color: tile.isArmed ? Theme.critical : Theme.fg
                            font.family: Theme.font
                            font.pixelSize: Theme.fontNormal
                            font.weight: tile.focused ? Font.DemiBold : Font.Normal
                        }
                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            textFormat: Text.PlainText
                            text: tile.isArmed ? "press again" : tile.modelData.letter
                            color: Theme.fgFaint
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSmall
                        }
                    }
                    MouseArea {
                        id: tileMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onEntered: if (root.armed === "") root.current = tile.index
                        onClicked: root.choose(tile.index)
                    }
                }
            }
        }

        Text {
            Layout.alignment: Qt.AlignHCenter
            textFormat: Text.PlainText
            text: root.armed !== "" ? "Press again to confirm · Esc to cancel" : Config.arcana ? "Arrows to move · Enter to choose · or press " + root.choices.map(c => c.letter).join(" ") + " · Esc to go back" : "Arrows to move · Enter to choose · Esc to go back"
            color: root.armed !== "" ? Theme.critical : Theme.fgFaint
            font.family: Theme.font
            font.pixelSize: Theme.fontSmall
        }
    }
}
