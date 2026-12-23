// WelcomeMachine.qml: the welcome's last page: what is missing and the one command that installs it, and what opens things.
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config
import qs.services
import "welcomeText.js" as Words

Item {
    id: root
    required property var tui

    // ---- what is installed: zoria-helper install --deps-json (tools/helper/install.cpp)
    property var deps: []
    property bool depsRead: false
    property bool optional: false
    readonly property var missing: deps.filter(d => !d.ok && (d.group === "required" || d.group === "recommended" || (optional && d.group === "optional")))
    readonly property int optionalCount: deps.filter(d => !d.ok && d.group === "optional").length
    readonly property var packages: missing.filter(d => d.fix.indexOf("sudo pacman") === 0).map(d => d.package)
    readonly property string command: packages.length ? "sudo pacman -S --needed " + packages.join(" ") : ""
    Process {
        running: true
        command: [Quickshell.shellPath("bin/zoria-helper"), "install", "--deps-json"]
        stdout: StdioCollector {
            onStreamFinished: {
                try { root.deps = JSON.parse(text) } catch (e) { root.deps = [] }
                root.depsRead = true
            }
        }
    }
    property string said: ""
    function copy() { if (command === "") return; Quickshell.execDetached(["sh", "-c", "printf '%s' \"$1\" | wl-copy", "sh", command]); said = "copied" }
    function install() {
        if (command === "") return
        root.tui.leave()                           // the terminal opens under this window
        Quickshell.execDetached([Config.terminal, "-e", "sh", "-c", command + "; echo; printf '[Enter] close'; read _"])
    }

    // ---- default apps: what is installed of the usual ones, and the browser the desktop opens links in
    property var found: ({ t: [], f: [], b: [] })
    property string browser: ""
    readonly property var terminalNames: ["alacritty", "foot", "kitty", "wezterm", "konsole", "gnome-terminal", "xfce4-terminal", "ghostty"]
    readonly property var fileManagerNames: ["nemo", "nautilus", "dolphin", "thunar", "pcmanfm-qt", "pcmanfm", "caja"]
    readonly property var browserFiles: ["firefox", "librewolf", "zen", "chromium", "google-chrome", "brave-browser", "vivaldi-stable", "org.qutebrowser.qutebrowser", "epiphany"]
    Process {
        running: true
        command: ["sh", "-c",
            "for c in " + root.terminalNames.join(" ") + "; do command -v $c >/dev/null 2>&1 && echo t:$c; done; "
            + "[ -x \"$1\" -o -f \"$2\" ] && echo f:zoria-files; "
            + "for c in " + root.fileManagerNames.join(" ") + "; do command -v $c >/dev/null 2>&1 && echo f:$c; done; "
            + "for d in " + root.browserFiles.join(" ") + "; do for dir in ${XDG_DATA_HOME:-$HOME/.local/share} /usr/share /usr/local/share; do "
            + "[ -f \"$dir/applications/$d.desktop\" ] && { echo b:$d.desktop; break; }; done; done; "
            + "echo cur:$(xdg-settings get default-web-browser 2>/dev/null)",
            "sh", Quickshell.shellPath("bin/zoria-files"), Quickshell.shellPath("vendor/index/src/index.cpp")]
        stdout: StdioCollector {
            onStreamFinished: {
                const lines = text.split("\n"), pick = p => lines.filter(l => l.indexOf(p) === 0).map(l => l.slice(p.length))
                root.found = { t: pick("t:"), f: pick("f:"), b: pick("b:") }
                root.browser = (pick("cur:")[0] || "").trim()
            }
        }
    }
    readonly property var apps: [
        { name: "terminal", list: found.t, now: Config.terminal, set: v => Settings.setConfig("terminal", v) },
        { name: "files", list: found.f, now: Config.fileManager, set: v => Settings.setConfig("fileManager", v) },
        { name: "web", list: found.b, now: browser, set: v => { Quickshell.execDetached(["xdg-settings", "set", "default-web-browser", v]); root.browser = v } }
    ]
    function plainName(v) { return v === "zoria-files" ? "INDEX" : String(v).replace(/\.desktop$/, "").replace(/^org\.qutebrowser\./, "").replace(/-stable$/, "") }
    function turn(i, d) { const a = apps[i]; if (a.list.length) a.set(a.list[(Math.max(a.list.indexOf(a.now), d > 0 ? -1 : 0) + d + a.list.length) % a.list.length]) }

    readonly property int boxed: missing.length ? 20 : 5
    readonly property int room: 5                  // rows of missing things that fit
    property int at: 0                             // the missing, then the three programs
    readonly property int first: Math.max(0, Math.min(at, missing.length - 1) - room + 1)
    readonly property var foot: [["↑ ↓", "choose"], ["← →", "change"]]
        .concat(command !== "" ? [["C", "copy the command", () => root.copy()], ["I", "run it in a terminal", () => root.install()]] : [])
        .concat(optionalCount > 0 ? [["O", optional ? "only what counts" : optionalCount + " optional ones", () => { root.optional = !root.optional; root.at = 0 }]] : [])
        .concat([["Enter", "begin", () => root.tui.leave()]])
    function key(ev) {
        const k = ev.key, app = at - missing.length
        if (k === Qt.Key_Down) at = Math.min(missing.length + apps.length - 1, at + 1)
        else if (k === Qt.Key_Up) at = Math.max(0, at - 1)
        else if ((k === Qt.Key_Left || k === Qt.Key_Right) && app >= 0) turn(app, k === Qt.Key_Right ? 1 : -1)
        else if (k === Qt.Key_C) copy()
        else if (k === Qt.Key_I) install()
        else if (k === Qt.Key_O && optionalCount > 0) { optional = !optional; at = 0 }
        else return false
        return true
    }

    WelcomeCell { tui: root.tui; col: 28; row: 2; text: Words.MACHINE.title; font.bold: true }
    WelcomeCell { tui: root.tui; col: 28; row: 3; text: Words.MACHINE.line; color: Theme.fgDim }

    WelcomeFrame { tui: root.tui; col: 28; row: 5; cols: 100; rows: root.boxed; title: "not here yet"; note: !root.depsRead ? "looking" : root.missing.length > root.room ? (Math.min(root.at, root.missing.length - 1) + 1) + " of " + root.missing.length : "" }
    WelcomeCell { tui: root.tui; col: 31; row: 7; visible: root.depsRead && root.missing.length === 0; text: Words.MACHINE.whole }
    Repeater {
        model: root.missing.slice(root.first, root.first + root.room)
        Item {
            id: dep
            required property var modelData
            required property int index
            readonly property bool here: root.first + index === root.at
            WelcomeCell { tui: root.tui; col: 31; row: 7 + dep.index * 3; cols: 94; font.bold: true; color: dep.here ? Theme.accent : Theme.fg; text: (dep.here ? "▸ " : "  ") + dep.modelData.what + (dep.modelData.group === "optional" ? "  (optional)" : "") }
            WelcomeCell { tui: root.tui; col: 33; row: 8 + dep.index * 3; cols: 92; color: Theme.fgDim; text: dep.modelData.why + (dep.here ? "  ·  " + dep.modelData.fix : "") }
        }
    }
    WelcomeCell { tui: root.tui; col: 31; row: 22; cols: 94; visible: root.command !== ""; text: "$ " + root.command + (root.said !== "" ? "   " + root.said : "") }

    WelcomeFrame { tui: root.tui; col: 28; row: 6 + root.boxed; cols: 100; rows: 8; title: "what opens things" }
    Repeater {
        model: root.apps.length
        Item {
            id: app
            required property int index
            readonly property var what: root.apps[index]
            readonly property bool here: root.at === root.missing.length + index
            x: Math.round(30 * root.tui.cw)
            y: (8 + root.boxed + index * 1.5) * root.tui.lh
            width: Math.round(94 * root.tui.cw)
            height: root.tui.lh
            Rectangle { width: Math.round(14 * root.tui.cw); height: parent.height; visible: app.here; color: Theme.accent }
            WelcomeCell { tui: root.tui; col: 1; text: app.what.name; font.bold: app.here; color: app.here ? Theme.onAccent : Theme.fg }
            WelcomeCell { tui: root.tui; col: 16; cols: 2; text: "◂"; MouseArea { anchors.fill: parent; onClicked: root.turn(app.index, -1) } }
            WelcomeCell { tui: root.tui; col: 18; cols: 24; text: root.plainName(app.what.now) || "none"; font.bold: app.here }
            WelcomeCell { tui: root.tui; col: 43; cols: 2; text: "▸"; MouseArea { anchors.fill: parent; onClicked: root.turn(app.index, 1) } }
            WelcomeCell { tui: root.tui; col: 47; cols: 46; color: Theme.fgDim; text: app.what.list.filter(v => v !== app.what.now).map(v => root.plainName(v)).join("  ") }
        }
    }
    WelcomeCell { tui: root.tui; col: 28; row: 15 + root.boxed; text: Words.MACHINE.bye; color: Theme.fgDim }
}
