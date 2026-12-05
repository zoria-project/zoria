// Sounds.qml — the interface sounds (PRESETS D37; the user's pick, "A, the terminal keyboard", slower and heavier): a key's
// clack as you type in the shell's own fields (components/TypingSounds.qml; never anywhere else, never read from the
// keyboard device), and a sound for a panel opening and closing, a notification, a critical warning, a workspace change, a
// screenshot and a switch flipped. Each kind has its switch on the INTERFACE SOUNDS page (Config.sound*, outside the presets).
// The sounds are ReviSH's own, drawn from nothing by `revish-assets sounds` (tools/assets/sounds.hpp) into assets/sounds.
//
// They play through QtMultimedia (services/sound/SoundBank.qml), loaded by URL so the shell runs without it: qt6-multimedia
// is optional. A test session (REVISH_TEST) never reaches the sound card: the bank is compiled but never made, and what would
// have played goes to the log the tests read over IPC ("sounds").
pragma Singleton
import QtQuick
import Quickshell
import qs.config

Singleton {
    id: root

    readonly property bool testSession: Quickshell.env("REVISH_TEST") === "1"
    property var bank: null
    property string bankState: "none"     // "ready"; "test" (compiled, never made); "missing" (no QtMultimedia: bankError says why)
    property string bankError: ""
    property var log: []                  // the last sounds that played (or, in a test, would have)
    property int lastKey: 0
    property real enterAt: 0              // Enter that closes the panel it was typed in is the panel's sound too

    // what each sound belongs to, for its switch
    readonly property var kinds: ({
        key1: "typing", key2: "typing", key3: "typing", key4: "typing", space: "typing", enter: "typing", back: "typing",
        open: "panels", close: "panels", notify: "notifications", alert: "alerts", workspace: "workspaces",
        shutter: "shutter", "toggle-on": "toggles", "toggle-off": "toggles"
    })
    function allowed(name) {
        if (!Config.sounds) return false
        switch (kinds[name]) {
        case "typing": return Config.soundTyping
        case "panels": return Config.soundPanels
        case "notifications": return Config.soundNotify
        case "alerts": return Config.soundAlerts
        case "workspaces": return Config.soundWorkspaces
        case "shutter": return Config.soundShutter
        case "toggles": return Config.soundToggles
        }
        return false
    }
    // "key" is any of the four keys, never the same one twice running
    function play(name) {
        if (name === "key") {
            lastKey = (lastKey + 1 + Math.floor(Math.random() * 3)) % 4
            name = "key" + (lastKey + 1)
        }
        if (!allowed(name)) return false
        if (name === "enter") enterAt = Date.now()
        log = log.concat([name]).slice(-64)
        if (bank) bank.play(name, Config.soundVolume)
        return true
    }
    function toggle(on) { play(on ? "toggle-on" : "toggle-off") }

    // the bank: compiled once, made when sounds are first switched on
    property var bankComponent: null
    function ensureBank() {
        if (bank || !Config.sounds) return
        if (!bankComponent) {
            bankComponent = Qt.createComponent(Qt.resolvedUrl("sound/SoundBank.qml"), Component.PreferSynchronous)
            if (bankComponent.status !== Component.Ready) {
                bankState = "missing"
                bankError = bankComponent.errorString()
                console.info("Sounds: no QtMultimedia, the shell stays silent (" + bankError.trim() + ")")
                return
            }
        }
        if (bankComponent.status !== Component.Ready) return
        if (testSession) { bankState = "test"; return }
        bank = bankComponent.createObject(null, { folder: Quickshell.shellPath("assets/sounds") })
        bankState = bank ? "ready" : "missing"
    }
    readonly property bool wanted: Config.sounds
    onWantedChanged: ensureBank()
    Component.onCompleted: ensureBank()

    // ------------------------------------------------------------------ panels: whatever opens or closes at once is one sound
    property bool panelOpened: false
    function panel(open) {
        panelOpened = panelOpened || open
        panelBatch.restart()
    }
    Timer {
        id: panelBatch
        interval: 30
        onTriggered: {
            if (root.panelOpened || Date.now() - root.enterAt > 300) root.play(root.panelOpened ? "open" : "close")
            root.panelOpened = false
        }
    }
    property string popupWas: ""
    Connections {
        target: Ui
        function onLauncherChanged() { root.panel(Ui.launcher) }
        function onSidebarChanged() { root.panel(Ui.sidebar) }
        function onAdminChanged() { root.panel(Ui.admin) }
        function onMediaChanged() { root.panel(Ui.media) }
        function onMenuChanged() { root.panel(Ui.menu) }
        function onHelpChanged() { root.panel(Ui.help) }
        function onSessionChanged() { root.panel(Ui.session) }
        function onDropConsoleChanged() { root.panel(Ui.dropConsole) }
        function onWorkspacesChanged() { root.panel(Ui.workspaces) }
        function onPopupChanged() {
            if (Ui.popup !== root.popupWas) root.panel(Ui.popup !== "")
            root.popupWas = Ui.popup
        }
    }

    // the floating panels (services/Panels.qml); not the ones the shell puts back as they were when it starts
    property var panelsWere: ({})
    Connections {
        target: Panels
        function onOpenChanged() {
            const now = Panels.open
            if (Panels.loaded)
                for (const k in now)
                    if (!!now[k] !== !!root.panelsWere[k]) root.panel(!!now[k])
            root.panelsWere = Object.assign({}, now)
        }
    }

    // ------------------------------------------------------------------ the rest
    // (a plain value, not a binding to KWin.current: a binding would follow it before the handler could compare)
    property int workspaceWas: 0
    property bool settled: false          // the first few seconds are the compositor saying where we are, not a switch
    Timer { interval: 3000; running: true; onTriggered: { root.workspaceWas = KWin.current; root.settled = true } }
    Connections {
        target: KWin
        function onCurrentChanged() {
            if (root.settled && KWin.current !== root.workspaceWas) root.play("workspace")
            if (root.settled) root.workspaceWas = KWin.current
        }
    }
    // a critical warning that was not waiting before (one already acknowledged and back again counts too)
    property var alertsWere: []
    Connections {
        target: Alerts
        function onPendingChanged() {
            const now = Alerts.pending.map(a => a.key)
            if (now.some(k => root.alertsWere.indexOf(k) < 0)) root.play("alert")
            root.alertsWere = now
        }
    }
    // services/Notifs.qml tells us of each notification that pops up; a screenshot's says the picture is taken
    function notification(appName, summary) {
        if (appName === "Screenshot") { if (!/fail/i.test(summary)) play("shutter") }
        else play("notify")
    }
}
