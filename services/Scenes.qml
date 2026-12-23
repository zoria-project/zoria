// Scenes.qml — living wallpapers (ROADMAP 233, 235). SCRIM draws them (vendor/scrim, bin/zoria-scrim --draw --pipe), on a
// surface of its own under every window; this starts it only while a living one is chosen, tells it which and when to rest,
// and says to the desktop's window (shell.qml) that it stands there. Until it does, and whenever it does not (left out,
// ended, a scene that cannot be drawn), the shell shows the scene's still picture itself.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    readonly property string program: Quickshell.shellPath("bin/zoria-scrim")
    // a test session draws no living one unless it is what it tests
    readonly property bool allowed: Compositor.nativeSession && (Quickshell.env("ZORIA_TEST") !== "1" || Quickshell.env("ZORIA_SCENES") === "1")
    property bool built: false
    property int fell: 0                               // how often it ended by itself with this scene: after three it is let be
    // AURORA moves the desktop already, and lies in the shell's own window, which a scene would cover
    readonly property string wanted: allowed && built && Config.wallpaperDetails && !Config.auroraOn && fell < 3 ? Wallpaper.scene : ""
    property string up: ""                             // the scene that stands on the screen now
    readonly property bool shows: up !== "" && up === wanted
    property string trouble: ""

    // ---- when it rests: SCRIM's own settings say of which of these it takes notice
    property var own: ({})
    function minds(what) { return !own.rest || own.rest[what] !== false }
    readonly property bool covered: Quickshell.screens.length > 0 && Quickshell.screens.every(s => Windows.nativeWindows.some(w => w.fullscreen && !w.minimized
        && (w.activated || (Windows.frontSource && Windows.frontSource.onFront(w))) && w.screens.indexOf(s) >= 0))
    readonly property bool rests: (minds("battery") && SysMon.batStatus === "Discharging") || (minds("fullscreen") && covered)
        || (minds("locked") && ShellLock.locked) || (minds("reducedMotion") && Config.reducedMotion)

    function tell(what) { if (drawer.running) drawer.write(JSON.stringify(what) + "\n") }
    onWantedChanged: {
        trouble = ""
        if (wanted === "") { up = ""; if (drawer.running) { tell({ quit: true }); drawer.running = false } }
        else if (drawer.running) tell({ show: wanted })
        else drawer.running = true
    }
    onRestsChanged: tell({ rest: rests })
    Connections { target: Wallpaper; function onSceneChanged() { root.fell = 0 } }

    Process {
        id: drawer
        command: [root.program, "--draw", "--pipe"]
        stdinEnabled: true
        onStarted: { root.tell({ rest: root.rests }); root.tell({ show: root.wanted }) }
        stdout: SplitParser {
            onRead: line => {
                let o
                try { o = JSON.parse(line) } catch (e) { return }
                if (o.up) { root.up = String(o.up); root.trouble = "" }
                else if (o.trouble && String(o.path) === root.wanted) { root.up = ""; root.trouble = String(o.trouble) }
            }
        }
        onExited: {
            root.up = ""
            if (root.wanted === "") return
            root.fell++                                // it was wanted: again, a little later each time
            again.restart()
        }
    }
    Timer { id: again; interval: 700 * Math.max(1, root.fell); onTriggered: if (root.wanted !== "" && !drawer.running) drawer.running = true }

    // ---- SCRIM's settings: what rests it, and another one every hour or day (it chooses, this only keeps the time)
    readonly property string base: Quickshell.env("ZORIA_BASE_CONFIG_HOME") || Quickshell.env("XDG_CONFIG_HOME") || (Quickshell.env("HOME") + "/.config")
    FileView {
        id: settings
        path: root.base + "/scrim/scrim.json"
        watchChanges: true
        printErrors: false
        onFileChanged: reload()
        onLoaded: { try { root.own = JSON.parse(text()) || {} } catch (e) {} }
    }
    readonly property int every: own.every === "hour" ? 3600 : own.every === "day" ? 86400 : 0
    Timer {
        running: root.every > 0 && root.built && root.allowed && !ShellLock.locked
        interval: 60000; repeat: true
        onTriggered: if (Date.now() / 1000 - (root.own.changed || 0) >= root.every && !next.running) next.running = true
    }
    Process { id: next; command: [root.program, "--next", "--due"] }

    function look() { probe.running = true }
    Process { id: probe; command: ["sh", "-c", "[ -x \"$1\" ]", "sh", root.program]; onExited: code => root.built = code === 0 }
    Component.onCompleted: look()
}
