// EverythingMenu.qml — one menu for everything the desktop can do, from the keyboard (Super+Alt+Space, `ui:menu`):
// Apps, Look, Capture, Toggles, Setup, System, Learn. Arrows move, Enter or Right goes in or does it, Left or Backspace
// goes back a level, Esc closes; typing filters the level you are on. It wears the preset like everything else, and
// glides in and out (components/Reveal.qml). A toggle shows whether it is on; a preset shows which one is in use.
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
    WlrLayershell.namespace: "zoria-menu"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: Ui.menu ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None
    Reveal { id: rev; open: Ui.menu; edge: "center" }

    property var path: []                         // the levels gone into (their labels)
    property int current: 0
    property string filter: ""

    function g(c) { return Theme.g(c) }
    function act(id) { return () => { Ui.menu = false; Shortcuts.run(id) } }
    function page(domain) { return () => { Ui.menu = false; Settings.openDomain(domain) } }
    // the whole tree; a node with `items` opens, one with `run` acts; `on` marks a toggle's state, `mark` a choice in use
    readonly property var tree: [
        { label: "Apps", glyph: g(0xF003B), hint: "Super+Space", run: act("ui:launcher") },
        { label: "Look", glyph: g(0xF03D8), items: [
            { label: "Presets", glyph: g(0xF0E0C), items: Settings.families.map(f => ({
                label: f.name, sub: f.group, glyph: g(0xF0E0C), mark: f.members.some(m => m.name === Config.presetName),
                run: () => { Ui.menu = false; Settings.applyPreset(f.head) } })) },
            { label: "Preset picture on the desktop", glyph: g(0xF02E9), on: Config.wallpaperFromPreset && Wallpaper.presetPicture !== "",
              run: () => Wallpaper.usePresetPicture(!Config.wallpaperFromPreset) },
            { label: "Random wallpaper from your folder", glyph: g(0xF02F9), run: act("wall:random") },
            { label: "Colours from the wallpaper", glyph: g(0xF0E0C), run: act("theme:wallpaper") },
            { label: "Night light", glyph: g(0xF0594), on: Display.night, run: () => Display.toggleNight() },
            { label: "All look settings", glyph: g(0xF0493), run: page("LOOK") }
        ] },
        { label: "Capture", glyph: g(0xF0E51), items: [
            { label: "Region to the clipboard", glyph: g(0xF0100), hint: "Print", run: act("shot:region-clip") },
            { label: "Region to a file", glyph: g(0xF0100), run: act("shot:region") },
            { label: "Whole screen", glyph: g(0xF0100), hint: "Super+Print", run: act("shot:full") },
            { label: "Text from a region", glyph: g(0xF021A), hint: "Ctrl+Super+Print", run: act("shot:ocr") },
            { label: Rec.active ? "Stop recording" : "Record the screen", glyph: g(0xF044A), hint: "Super+Shift+R", on: Rec.active, run: act("rec:screen") },
            { label: "Record a region", glyph: g(0xF044A), run: act("rec:region") }
        ] },
        { label: "Toggles", glyph: g(0xF0521), items: [
            { label: "Wi-Fi", glyph: g(0xF05A9), on: Net.wifiEnabled, run: () => Net.setWifi(!Net.wifiEnabled) },
            { label: "Bluetooth", glyph: g(0xF00AF), on: Bt.enabled, run: () => Bt.toggle() },
            { label: "Do not disturb", glyph: g(0xF009B), on: Notifs.dnd, run: () => { Notifs.dnd = !Notifs.dnd } },
            { label: "Night light", glyph: g(0xF0594), on: Display.night, run: () => Display.toggleNight() },
            { label: "Stay awake", glyph: g(0xF0176), on: SleepLock.active, run: () => SleepLock.toggle() },
            { label: "Sound", glyph: Audio.muted ? g(0xF0581) : g(0xF057E), on: !Audio.muted, run: () => Audio.toggleMute() }
        ] },
        { label: "Setup", glyph: g(0xF0493), items: [
            { label: "Network", glyph: g(0xF05A9), run: page("NETWORK") },
            { label: "Bluetooth", glyph: g(0xF00AF), run: page("BLUETOOTH") },
            { label: "Sound", glyph: g(0xF057E), run: page("SOUND") },
            { label: "Displays", glyph: g(0xF0379), run: page("DISPLAYS") },
            { label: "Power", glyph: g(0xF0425), run: page("POWER") },
            { label: "Keyboard and mouse", glyph: g(0xF030C), run: page("INPUT") },
            { label: "Shortcuts", glyph: g(0xF030C), run: page("SHORTCUTS") },
            { label: "Your picture", glyph: g(0xF0009), run: () => { Ui.menu = false; Avatar.pick() } },
            { label: "All settings", glyph: g(0xF0493), run: page("PRESETS") }
        ] },
        { label: "System", glyph: g(0xF0425), items: [
            { label: "Lock", glyph: Theme.gLock, hint: "Super+L", run: () => { Ui.menu = false; Compositor.lock() } },
            { label: "Sleep, log out, restart, shut down…", glyph: Theme.gPower, hint: "Super+Esc", run: act("ui:session") },
            { label: "Control centre", glyph: Theme.gControl, hint: "Super+C", run: act("ui:control") },
            { label: "Console", glyph: Theme.gTerminal, hint: "Super+`", run: () => { Ui.menu = false; Ui.dropConsole = true } },
            { label: "Window scanner", glyph: Theme.gScan, hint: "Super+I", run: () => { Ui.menu = false; Ui.scanner = true } },
            { label: "Reload the shell", glyph: Theme.gRestart, run: act("ui:reload") }
        ] },
        { label: "Learn", glyph: g(0xF0625), items: [
            { label: "Keyboard shortcuts", glyph: g(0xF030C), hint: "Super+/", run: act("ui:help") },
            { label: "The welcome tour", glyph: g(0xF0625), run: () => { Ui.menu = false; Ui.openWelcome() } }
        ] }
    ]
    readonly property var level: {
        let nodes = tree
        for (const name of path) {
            const n = nodes.find(x => x.label === name)
            if (!n || !n.items) break
            nodes = n.items
        }
        return nodes
    }
    readonly property var shown: filter === "" ? level : level.filter(n => n.label.toLowerCase().indexOf(filter.toLowerCase()) >= 0)

    function enter(i) {
        const n = shown[i]
        if (!n) return
        if (n.items) { path = path.concat([n.label]); filter = ""; field.text = ""; current = 0; return }
        if (n.run) n.run()
    }
    function back() {
        if (path.length === 0) { Ui.menu = false; return }
        path = path.slice(0, -1); filter = ""; field.text = ""; current = 0
    }

    function opened() { path = []; filter = ""; field.text = ""; current = 0; Qt.callLater(() => field.forceActiveFocus()) }
    Connections { target: Ui; function onMenuChanged() { if (Ui.menu) root.opened() } }
    Component.onCompleted: if (Ui.menu) opened()           // built on the first open (shell.qml): that open has passed already

    Rectangle {
        anchors.fill: parent
        opacity: rev.progress
        color: Theme.scrim
        MouseArea { anchors.fill: parent; onClicked: Ui.menu = false }
    }

    Box {
        id: card
        width: Math.min(560, parent.width - 40)
        height: Math.min(parent.height - 80, column.implicitHeight + 2 * (Theme.pad + 6))
        anchors.centerIn: parent
        ceremonial: true
        brackets: !Theme.tonal
        color: Theme.surface
        opacity: rev.progress
        scale: rev.scale
        MouseArea { anchors.fill: parent }                 // a click inside does not close it

        ColumnLayout {
            id: column
            anchors.fill: parent
            anchors.margins: Theme.pad + 6
            spacing: Theme.gap

            RowLayout {                                    // where you are, and the filter
                Layout.fillWidth: true
                spacing: 8
                Text {
                    text: Theme.plain ? Theme.gSearch : ">"
                    color: Theme.fgDim
                    font.family: Theme.font
                    font.pixelSize: Theme.fontLarge
                }
                Text {
                    textFormat: Text.PlainText
                    text: (["Menu"].concat(root.path)).join("  ›  ") + "  ›"
                    color: Theme.fgDim
                    font.family: Theme.font
                    font.pixelSize: Theme.fontNormal
                }
                TextInput {
                    id: field
                    clip: true
                    autoScroll: true
                    Layout.minimumWidth: 0
                    Layout.preferredWidth: 1
                    Layout.fillWidth: true
                    color: Theme.fg
                    font.family: Theme.font
                    font.pixelSize: Theme.fontNormal
                    onTextChanged: { root.filter = text; root.current = 0 }
                    Keys.onPressed: ev => {
                        const k = ev.key
                        if (k === Qt.Key_Escape) { if (root.path.length > 0) root.back(); else Ui.menu = false }
                        else if (k === Qt.Key_Down || k === Qt.Key_Tab) root.current = Math.min(root.shown.length - 1, root.current + 1)
                        else if (k === Qt.Key_Up || k === Qt.Key_Backtab) root.current = Math.max(0, root.current - 1)
                        else if (k === Qt.Key_Return || k === Qt.Key_Enter || k === Qt.Key_Right) root.enter(root.current)
                        else if (k === Qt.Key_Left || (k === Qt.Key_Backspace && text === "")) root.back()
                        else return
                        ev.accepted = true
                    }
                    Text {
                        visible: field.text === ""
                        text: "type to filter"
                        color: Theme.fgFaint
                        font: field.font
                    }
                }
            }

            ListView {
                id: list
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, 520)
                clip: true
                model: root.shown
                currentIndex: root.current
                interactive: contentHeight > height
                spacing: 2
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    required property int index
                    readonly property bool sel: index === root.current
                    width: ListView.view.width
                    height: 40
                    radius: Theme.tonal ? 12 : Math.min(Theme.radius, 6)
                    color: sel ? (Theme.tonal ? Theme.accentSoft : Theme.accent) : rowMouse.containsMouse ? Theme.bgRaised : "transparent"
                    readonly property color ink: sel && !Theme.tonal ? Theme.onAccent : sel ? Theme.accentInk : Theme.fg
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 12
                        Text { textFormat: Text.PlainText; text: row.modelData.glyph || ""; color: row.ink; font.family: Theme.font; font.pixelSize: 17; Layout.preferredWidth: 22 }
                        Text {
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: row.modelData.label
                            color: row.ink
                            font.family: Theme.font
                            font.pixelSize: Theme.fontNormal
                            font.weight: row.sel ? Font.DemiBold : Font.Normal
                            elide: Text.ElideRight
                        }
                        Text {
                            visible: !!row.modelData.sub
                            textFormat: Text.PlainText
                            text: row.modelData.sub || ""
                            color: row.sel && !Theme.tonal ? Theme.onAccent : Theme.fgFaint
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSmall
                        }
                        Text {
                            visible: row.modelData.on !== undefined || !!row.modelData.mark
                            text: row.modelData.mark ? "in use" : row.modelData.on ? "on" : "off"
                            color: row.sel && !Theme.tonal ? Theme.onAccent : (row.modelData.on || row.modelData.mark) ? Theme.accentInk : Theme.fgFaint
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.DemiBold
                        }
                        Text {
                            visible: !!row.modelData.hint
                            textFormat: Text.PlainText
                            text: row.modelData.hint || ""
                            color: row.sel && !Theme.tonal ? Theme.onAccent : Theme.fgFaint
                            font.family: Theme.font
                            font.pixelSize: Theme.fontSmall
                        }
                        Text {
                            visible: !!row.modelData.items
                            text: "›"
                            color: row.ink
                            font.family: Theme.font
                            font.pixelSize: Theme.fontLarge
                        }
                    }
                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onEntered: root.current = row.index
                        onClicked: root.enter(row.index)
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                text: "↑↓ move   ⏎ choose   ← back   esc close"
                color: Theme.fgFaint
                font.family: Theme.font
                font.pixelSize: Theme.fontSmall
            }
        }
    }
}
