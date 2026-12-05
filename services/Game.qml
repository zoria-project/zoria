// Game.qml — GAME: the desktop gets out of the way of whatever is running full screen.
//
// Different from SEANS (cinema): that one is about watching — this one is about frames.
// KWin animations and blur go off, the power profile goes to performance, the shell stops
// its own animations, cava and the visualiser stop, the dock will not pop out when the
// pointer hits the bottom edge, and nothing is allowed to blank the screen.
//
// Everything it changes is remembered first and put back exactly as it was.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Services.UPower
import qs.config

Singleton {
    id: root

    property bool active: false
    property var saved: ({})
    property bool tookSleepLock: false
    property string status: ""
    property bool stateLoaded: false
    property string pendingKwinMode: ""
    property string currentKwinMode: ""
    property bool clearRecoveryAfterKwinOff: false

    function toggle() { setActive(!active) }

    function setActive(on) {
        if (on === active) return
        if (on) {
            saved = {
                dnd: Notifs.dnd,
                crt: Config.crtEffects,
                idleFade: Config.idleFadeSeconds,
                dock: Config.dockVisibility,
                osd: Config.osdEnabled,
                vis: Config.visualizer,
                visDesk: Config.visualizerDesktop,
                anim: Theme.anim,
                profile: PowerProfiles.profile
            }
            recoveryFile.setText(JSON.stringify({ active: true, saved: saved }, null, 2) + "\n")
            Notifs.dnd = true
            Config.crtEffects = false
            Config.visualizer = false
            Config.visualizerDesktop = false
            Config.osdEnabled = false
            Config.idleFadeSeconds = 5
            Config.dockVisibility = "autohide"
            Theme.anim = 0
            if (PowerProfiles.hasPerformanceProfile) PowerProfiles.profile = PowerProfile.Performance
            if (!SleepLock.active) { SleepLock.setActive(true); tookSleepLock = true }
            kwin(true)
            active = true
            notify("GAME", "effects off, performance profile, nothing will interrupt you")
        } else {
            Notifs.dnd = !!saved.dnd
            Config.crtEffects = saved.crt !== undefined ? saved.crt : true
            Config.visualizer = saved.vis !== undefined ? saved.vis : true
            Config.visualizerDesktop = !!saved.visDesk
            Config.osdEnabled = saved.osd !== undefined ? saved.osd : true
            Config.idleFadeSeconds = saved.idleFade !== undefined ? saved.idleFade : 120
            Config.dockVisibility = saved.dock || "autohide"
            Theme.anim = saved.anim !== undefined ? saved.anim : 120
            if (saved.profile !== undefined) PowerProfiles.profile = saved.profile
            if (tookSleepLock) { SleepLock.setActive(false); tookSleepLock = false }
            clearRecoveryAfterKwinOff = true
            kwin(false)
            active = false
            notify("GAME", "desktop back to normal")
        }
    }

    // KWin's own eye candy: blur, background contrast and the animation speed.
    // All of it is kwinrc (your user config) plus a reconfigure — nothing system-wide.
    function kwin(off) {
        const mode = off ? "on" : "off"
        if (proc.running) { pendingKwinMode = mode; return }
        currentKwinMode = mode
        proc.command = ["sh", Quickshell.shellPath("scripts/gamemode.sh"), mode]
        proc.running = true
    }
    Process {
        id: proc
        stdout: StdioCollector { onStreamFinished: if (text.trim() !== "") root.status = text.trim().split("\n").pop() }
        onExited: (code, exitStatus) => {
            if (root.currentKwinMode === "off" && root.clearRecoveryAfterKwinOff && code === 0) {
                root.clearRecoveryAfterKwinOff = false
                recoveryFile.setText("{}\n")
            }
            if (root.pendingKwinMode === "") return
            const mode = root.pendingKwinMode
            root.pendingKwinMode = ""
            root.currentKwinMode = mode
            proc.command = ["sh", Quickshell.shellPath("scripts/gamemode.sh"), mode]
            proc.running = true
        }
    }

    function recover(state) {
        if (!state || !state.active || !state.saved) return
        saved = state.saved
        Notifs.dnd = !!saved.dnd
        Config.crtEffects = saved.crt !== undefined ? saved.crt : true
        Config.visualizer = saved.vis !== undefined ? saved.vis : true
        Config.visualizerDesktop = !!saved.visDesk
        Config.osdEnabled = saved.osd !== undefined ? saved.osd : true
        Config.idleFadeSeconds = saved.idleFade !== undefined ? saved.idleFade : 120
        Config.dockVisibility = saved.dock || "autohide"
        Theme.anim = saved.anim !== undefined ? saved.anim : 120
        if (saved.profile !== undefined) PowerProfiles.profile = saved.profile
        clearRecoveryAfterKwinOff = true
        kwin(false)
        status = "recovered settings left by an interrupted GAME mode"
        notify("GAME RECOVERY", "restored the desktop after an interrupted game mode")
    }

    FileView {
        id: recoveryFile
        path: Quickshell.statePath("game-mode.json")
        printErrors: false
        onLoaded: {
            let state = ({})
            try { state = JSON.parse(recoveryFile.text()) || ({}) } catch (e) {}
            root.stateLoaded = true
            if (state.active) recoveryTimer.state = state
        }
        onLoadFailed: root.stateLoaded = true
    }
    Timer {
        id: recoveryTimer
        property var state: ({})
        interval: 1200
        running: !!state.active
        onTriggered: { root.recover(state); state = ({}) }
    }

    function notify(title, body) {
        Quickshell.execDetached(["notify-send", "-a", "ReviSH", "-i", "applications-games", String(title), String(body)])
    }
}
