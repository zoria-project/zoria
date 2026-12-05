// Hotkeys.qml — receives global shortcuts from the KWin script (kwin/revish-shortcuts).
// The script fires NameHasOwner("re.v1.<action>") at the bus driver; dbus-monitor sees it.
// The old "gits.unix.<action>" prefix is still accepted, so a half-migrated system works.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    signal triggered(string action)
    property bool metaRuntimeSynced: false

    // Repair runtime registration after KGlobalAccel has started. Doing this
    // only from the launcher handler was circular when bare Meta was missing.
    Timer {
        interval: 2500
        running: !Compositor.nativeSession
        repeat: false
        onTriggered: {
            root.metaRuntimeSynced = true
            Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/meta-debug.sh"), "fix"])
        }
    }

    // the fixed bindings the KWin script registers (kwin/revish-shortcuts/contents/code/main.js).
    // Kept here as well so the shortcut sheet can show them; rebinding happens in
    // System Settings → Shortcuts → KWin, and your own ones live in TUNER → SHORTCUTS.
    // Hyprland and Wayfire: the sheet is generated from the same table the adapters render (C6).
    property var generated: []
    readonly property var fixed: generated.length > 0 ? generated : legacyFixed
    Process {
        running: Compositor.hyprland || Compositor.wayfire
        command: [Quickshell.shellPath("bin/revish-helper"), "adapter", "keysheet"]
        stdout: StdioCollector { onStreamFinished: { try { root.generated = JSON.parse(text) } catch (e) {} } }
    }
    readonly property var legacyFixed: [
        { key: "Meta", label: "launcher" },
        { key: "Meta+`", label: "workspace switcher (tab/arrows select, enter confirms)" },
        { key: "Meta+Shift+`", label: "windows, grouped by workspace (native labwc menu)" },
        { key: "Meta+Esc", label: "admin panel" },
        { key: "Meta+N", label: "CONTROL — control center" },
        { key: "Meta+M", label: "TAPEDECK — media panel" },
        { key: "Meta+Shift+V", label: "clipboard history" },
        { key: "Print", label: "screenshot region → clipboard" },
        { key: "Meta+Shift+R", label: "screenshot region → file" },
        { key: "Meta+Shift+F", label: "screenshot full screen" },
        { key: "Meta+Shift+N", label: "night light" }
    ]

    function shot(mode) {
        // Let the Print key-up event finish before Spectacle grabs input.
        const settle = mode.indexOf("region") === 0 ? "250" : "0"
        Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/screenshot.sh"), mode, Config.screenshotDir, settle])
    }

    function run(action) {
        triggered(action)
        switch (action) {
        case "launcher":
            // Plasma 6.1+ keeps modifier-only bindings in KGlobalAccel runtime state.
            // The working fallback performs the v2 D-Bus assignment from inside the
            // graphical session once, then future bare-Meta presses arrive normally.
            if (!Compositor.nativeSession && !metaRuntimeSynced) {
                metaRuntimeSynced = true
                Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/meta-debug.sh"), "fix"])
            }
            Ui.toggleLauncher()
            break
        case "admin": Ui.toggleAdmin(); break
        case "control": Ui.toggleSidebar(); break
        case "media": Panels.toggle("media"); break
        case "clipboard": if (Ui.launcher) Ui.launcher = false; else Ui.openClipboard(); break
        case "shot-clip": shot("region-clip"); break
        case "shot-region": shot("region"); break
        case "shot-full": shot("full"); break
        case "night": Display.toggleNight(); break
        case "help": Ui.toggleHelp(); break
        case "auth-open": Ui.authEvent(true); break
        case "windows": Windows.kwinEvent(); break
        case "auth-close": Ui.authEvent(false); break
        default:
            // your own bindings (TUNER → SHORTCUTS) arrive as "u-<slug of the key>"
            if (action.indexOf("u-") === 0) Shortcuts.fire(action.slice(2))
            break
        }
    }

    Process {
        id: monitor
        running: !Debug.off("dbus")
        command: ["dbus-monitor", "--session", "type='method_call',interface='org.freedesktop.DBus',member='NameHasOwner'"]
        stdout: SplitParser {
            onRead: data => {
                const m = data.match(/string "(?:gits\.unix|re\.v1)\.([a-z0-9-]+)"/)
                if (m) root.run(m[1])
            }
        }
        onExited: restart.start()
    }
    Timer { id: restart; interval: 3000; onTriggered: monitor.running = !Debug.off("dbus") }
}
