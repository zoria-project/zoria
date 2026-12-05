// ControlForm.qml — CONTROL as a settings screen of dot leaders (PRESETS 4.8, `dotLeaders`): `Volume . . . . . : [ 40]`.
// Up / Down choose a line, Enter or a click acts on it (toggles flip, sliders move with Left / Right, session actions
// ask for a second Enter), Esc ends. It replaces the panel layout of Sidebar.qml while the knob is on.
import QtQuick
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components

PanelWindow {
    id: root
    screen: Ui.targetScreen || Quickshell.screens[0]
    anchors { top: true; left: true; right: true; bottom: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    visible: Ui.sidebar && Config.dotLeaders
    WlrLayershell.namespace: "revish-sidebar"
    WlrLayershell.layer: WlrLayer.Top
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.OnDemand
    mask: Region { item: frame }

    property int sel: 0
    property int armed: -1                                  // a session action waiting for its second Enter
    readonly property int cols: 64
    readonly property int leaderTo: 26                      // the colon sits in this column

    function leader(label) {
        let s = label + " "
        while (s.length < root.leaderTo - 1) s += (s.length % 2 === 1 ? "." : " ")
        return s.padEnd(root.leaderTo - 1, " ") + ": "
    }
    function pct(v) { return String(Math.max(0, Math.min(100, Math.round(v * 100)))).padStart(3, " ") }
    function bar(v, n) { const f = Math.round(Math.max(0, Math.min(1, v)) * n); return "[" + "#".repeat(f) + ".".repeat(n - f) + "]" }
    function quickActive(key) {
        if (key === "wifi") return Net.wifiEnabled
        if (key === "bluetooth") return Bt.enabled
        if (key === "night") return Display.night
        if (key === "dnd") return Notifs.dnd
        if (key === "mute") return Audio.muted
        if (key === "mic") return Audio.micMuted
        if (key === "awake") return SleepLock.active
        return false
    }
    function triggerQuick(key) {
        Sounds.toggle(key === "mail" || QuickToggles.get(key) && QuickToggles.get(key).command ? true : !quickActive(key))
        if (key === "wifi") Net.setWifi(!Net.wifiEnabled)
        else if (key === "bluetooth") Bt.toggle()
        else if (key === "night") Display.toggleNight()
        else if (key === "dnd") Notifs.dnd = !Notifs.dnd
        else if (key === "mute") Audio.toggleMute()
        else if (key === "mic") Audio.toggleMic()
        else if (key === "awake") SleepLock.toggle()
        else if (key === "mail") Quickshell.execDetached(["xdg-open", "mailto:"])
        else { const item = QuickToggles.get(key); if (item && item.command) Quickshell.execDetached(["sh", "-lc", item.command]) }
    }

    // lines: { kind: toggle | slider | meter | action, label, value (text), run(), step(d), danger }
    readonly property var lines: {
        const out = []
        for (const key of Config.quickToggles) {
            const item = QuickToggles.get(key)
            if (!item) continue
            if ((key === "bluetooth" && !Bt.available) || (key === "mic" && !Audio.micReady)) continue
            const k = key
            out.push({ kind: "toggle", label: item.title, value: root.quickActive(k) ? "ON " : "OFF", on: root.quickActive(k), run: () => root.triggerQuick(k) })
        }
        out.push({ kind: "slider", label: "Volume", value: "[" + root.pct(Audio.volume) + "] " + root.bar(Audio.volume, 20),
                   run: () => Audio.toggleMute(), step: d => Audio.step(d * 0.05) })
        if (Display.brightnessAvailable)
            out.push({ kind: "slider", label: "Brightness", value: "[" + root.pct(Display.brightness) + "] " + root.bar(Display.brightness, 20),
                       run: null, step: d => Display.setBrightness(Display.brightness + d * 0.05) })
        out.push({ kind: "meter", label: "CPU", value: root.bar(SysMon.cpu, 20) + " " + root.pct(SysMon.cpu) + "%" })
        out.push({ kind: "meter", label: "Memory", value: root.bar(SysMon.mem, 20) + " " + root.pct(SysMon.mem) + "%" })
        out.push({ kind: "meter", label: "Disk", value: root.bar(SysMon.disk, 20) + " " + root.pct(SysMon.disk) + "%" })
        out.push({ kind: "meter", label: "Notifications", value: String(Notifs.history.length) })
        out.push({ kind: "action", label: "Lock the screen", value: "ENTER", run: () => Compositor.lock() })
        out.push({ kind: "action", label: "Suspend", value: "ENTER", run: () => Quickshell.execDetached(["systemctl", "suspend"]), confirm: true })
        out.push({ kind: "action", label: "Log off", value: "ENTER", run: () => Compositor.logout(), confirm: true, danger: true })
        out.push({ kind: "action", label: "Restart", value: "ENTER", run: () => Quickshell.execDetached(["systemctl", "reboot"]), confirm: true, danger: true })
        out.push({ kind: "action", label: "Power off", value: "ENTER", run: () => Quickshell.execDetached(["systemctl", "poweroff"]), confirm: true, danger: true })
        return out
    }
    function act(i) {
        const l = lines[i]
        if (!l || !l.run) return
        if (l.confirm && armed !== i) { armed = i; return }
        armed = -1
        l.run()
    }

    Box {
        id: frame
        ceremonial: true
        width: root.cols * Cell.w
        height: (root.lines.length + 6) * Cell.h
        x: Cell.snapW((parent.width - width) / 2)
        y: Cell.snapH(Math.max(Cell.h, (parent.height - height) / 3))
        focus: true
        Keys.onPressed: ev => {
            const n = root.lines.length
            if (ev.key === Qt.Key_Escape) { Ui.closeSidebar(); ev.accepted = true }
            else if (ev.key === Qt.Key_Down) { root.sel = Math.min(n - 1, root.sel + 1); root.armed = -1; ev.accepted = true }
            else if (ev.key === Qt.Key_Up) { root.sel = Math.max(0, root.sel - 1); root.armed = -1; ev.accepted = true }
            else if (ev.key === Qt.Key_Left || ev.key === Qt.Key_Right) {
                const l = root.lines[root.sel]
                if (l && l.step) l.step(ev.key === Qt.Key_Right ? 1 : -1)
                ev.accepted = true
            }
            else if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter || ev.key === Qt.Key_Space) { root.act(root.sel); ev.accepted = true }
        }

        CellText { x: Cell.snapW((frame.width - width) / 2); y: Cell.h; text: "CONTROL"; color: Theme.high }
        CellText { x: Cell.w; y: Cell.h * 2; text: "Command ===> "; color: Theme.fg }
        Column {
            x: Cell.w; y: Cell.h * 4
            Repeater {
                model: root.lines
                Item {
                    id: line
                    required property var modelData
                    required property int index
                    readonly property bool on: index === root.sel
                    width: frame.width - 2 * Cell.w; height: Cell.h
                    CellText {
                        text: root.leader(line.modelData.label) + (root.armed === line.index ? "ENTER AGAIN" : line.modelData.value)
                        width: parent.width
                        reverse: line.on
                        color: line.modelData.danger ? Theme.critical : line.modelData.on ? Theme.high : Theme.fg
                    }
                    MouseArea { anchors.fill: parent; hoverEnabled: true
                        onEntered: root.sel = line.index
                        onClicked: { root.sel = line.index; root.act(line.index) } }
                }
            }
        }
        CellText { x: Cell.w; y: frame.height - Cell.h * 2; text: "Up/Down select  Enter act  Left/Right adjust  Esc end"; color: Theme.fgDim }
    }
}
