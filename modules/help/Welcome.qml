// Welcome.qml: the first-run welcome, drawn as a terminal program would be (the user, 2026-12-23: "zrób też welcome panel,
// który cię greetuje możliwościami wyboru tapety customizacją etc typu TUI i niech objaśnia funkcjonalność i filozofię
// shella"). Seven pages on one grid of letters, 132 by 40, in the preset's own colours and terminal font. Shown once, at the
// first start of a ZORIA session (Config.welcomeDone); >welcome in the launcher, or `ipc call welcome open`, opens it again.
// Every word is in welcomeText.js. A preset loads the shell again: services/Ui.qml remembers the page meanwhile.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components
import "welcomeText.js" as Words

PanelWindow {
    id: root
    screen: Ui.targetScreen || Quickshell.screens[0]

    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    visible: Ui.welcome && !Ui.authPending

    WlrLayershell.namespace: "zoria-welcome"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: visible ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

    property int step: 0
    readonly property int last: Words.PAGES.length - 1
    readonly property var seen: Ui.welcomeSeen.split(",").filter(x => x !== "").map(Number)
    function go(n) {
        step = Math.max(0, Math.min(last, n))
        keep()
        card.forceActiveFocus()
    }
    function keep() {
        Ui.welcomePage = step
        if (seen.indexOf(step) < 0) Ui.welcomeSeen = seen.concat([step]).join(",")
    }
    function leave() { Ui.finishWelcome() }
    function asked() { if (Ui.welcomeStep >= 0) { const n = Ui.welcomeStep; Ui.welcomeStep = -1; go(n) } }
    Connections { target: Ui; function onWelcomeStepChanged() { root.asked() } }
    // the first start is noticed in services/Ui.qml: this window is built only when it opens
    function opened() { go(Ui.welcomePage); asked() }                       // where it was, before a preset or the launcher
    onVisibleChanged: if (visible) opened()
    Component.onCompleted: if (visible) opened()          // built already open (shell.qml)

    // ---- the grid: as large as the screen lets 132 by 40 letters be, and no larger than a terminal's
    readonly property int cols: 132
    readonly property int rows: 40
    TextMetrics { id: rule; font.family: Theme.terminalFont; font.pixelSize: 100; text: "MMMMMMMMMM" }
    readonly property int px: Math.max(7, Math.floor(Math.min(18 * Math.max(1, Theme.uiScale),
        (width - 56) / (cols * rule.advanceWidth / 1000), (height - 56) / (rows * 1.27))))
    TextMetrics { id: cell; font.family: Theme.terminalFont; font.pixelSize: root.px; text: "MMMMMMMMMM" }

    Rectangle { anchors.fill: parent; color: Theme.alpha(Theme.bg, 0.4) }       // light: every choice shows behind this window

    FocusScope {
        id: card
        readonly property real cw: cell.advanceWidth / 10
        readonly property int lh: Math.round(root.px * 1.27)
        readonly property int px: root.px
        readonly property color paper: Theme.alpha(Theme.bg, 1)
        readonly property int step: root.step
        readonly property bool shown: root.visible
        function next() { root.go(root.step + 1) }
        function leave() { root.leave() }
        anchors.centerIn: parent
        width: Math.round(root.cols * cw) + 32
        height: root.rows * lh + 28
        focus: true

        Keys.onPressed: ev => {
            const k = ev.key, plain = !(ev.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier))
            ev.accepted = true
            if (k === Qt.Key_Escape) root.leave()
            else if (k === Qt.Key_Backtab || k === Qt.Key_PageUp || (k === Qt.Key_Tab && ev.modifiers & Qt.ShiftModifier)) root.go(root.step - 1)
            else if (k === Qt.Key_Tab || k === Qt.Key_PageDown) root.go(root.step + 1)
            else if (page.item && page.item.key(ev)) return
            else if (plain && k >= Qt.Key_1 && k <= Qt.Key_7) root.go(k - Qt.Key_1)
            else if (k === Qt.Key_Return || k === Qt.Key_Enter) { if (root.step === root.last) root.leave(); else root.go(root.step + 1) }
            else ev.accepted = false
        }

        Rectangle {
            anchors.fill: parent
            color: card.paper
            radius: Theme.radius > 0 ? Math.min(12, Theme.radius) : 0
            border.width: 1
            border.color: Theme.lineDim
        }
        MouseArea { anchors.fill: parent; onClicked: card.forceActiveFocus() }

        Item {
            id: sheet
            x: 16
            y: 14
            width: parent.width - 32
            height: parent.height - 28

            WelcomeFrame { tui: card; cols: root.cols; rows: root.rows; title: "ZORIA"; note: "welcome" }
            Rectangle { x: Math.round(24.5 * card.cw); y: card.lh; width: 1; height: 36.5 * card.lh; color: Theme.lineDim }
            Rectangle { x: Math.round(card.cw / 2); y: Math.round(37.5 * card.lh); width: parent.width - 2 * x; height: 1; color: Theme.alpha(Theme.fgDim, 0.5) }

            // the pages
            Repeater {
                model: Words.PAGES
                Item {
                    id: entry
                    required property string modelData
                    required property int index
                    readonly property bool here: index === root.step
                    x: Math.round(2 * card.cw)
                    y: (3 + index * 2) * card.lh
                    width: Math.round(20 * card.cw)
                    height: card.lh
                    Rectangle { anchors.fill: parent; color: entry.here ? Theme.accent : over.containsMouse ? Theme.alpha(Theme.fg, 0.1) : "transparent" }
                    WelcomeCell {
                        tui: card; col: 1; font.bold: entry.here
                        text: (entry.index + 1) + "  " + entry.modelData
                        color: entry.here ? Theme.onAccent : root.seen.indexOf(entry.index) >= 0 ? Theme.fgDim : Theme.fg
                    }
                    WelcomeCell { tui: card; col: 18; visible: !entry.here && root.seen.indexOf(entry.index) >= 0; text: "✓"; color: Theme.fgDim }
                    MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: root.go(entry.index) }
                }
            }

            Loader {
                id: page
                anchors.fill: parent
                active: root.visible
                sourceComponent: [hello, look, wall, parts, how, why, machine][root.step]
            }

            // what the keys do here; each is a button too
            Row {
                x: Math.round(3 * card.cw)
                y: 38 * card.lh
                spacing: Math.round(3 * card.cw)
                Repeater {
                    model: page.item ? page.item.foot : []
                    Item {
                        id: hint
                        required property var modelData
                        width: say.x + say.width
                        height: card.lh
                        Rectangle { width: cap.width + 2 * card.cw; height: card.lh; color: press.containsMouse ? Theme.accent : Theme.fg }
                        WelcomeCell { id: cap; tui: card; col: 1; text: hint.modelData[0]; font.bold: true; color: press.containsMouse ? Theme.onAccent : card.paper }
                        WelcomeCell { id: say; tui: card; x: cap.width + Math.round(3 * card.cw); text: hint.modelData[1]; color: Theme.fgDim }
                        MouseArea { id: press; anchors.fill: parent; hoverEnabled: !!hint.modelData[2]; enabled: !!hint.modelData[2]; onClicked: { card.forceActiveFocus(); hint.modelData[2]() } }
                    }
                }
            }
        }
        Crt { anchors.fill: parent; z: 50; running: root.visible }
    }

    Component { id: hello; WelcomeHello { tui: card; onAsked: n => root.go(n) } }
    Component { id: look; WelcomeLook { tui: card } }
    Component { id: wall; WelcomeWall { tui: card } }
    Component { id: parts; WelcomeParts { tui: card } }
    Component { id: how; WelcomeWords { tui: card; text: Words.HOW } }
    Component { id: why; WelcomeWords { tui: card; text: Words.WHY; hare: true } }
    Component { id: machine; WelcomeMachine { tui: card } }
}
