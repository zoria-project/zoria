// Ui.qml — open/closed state of every panel and bar popup, shared by modules and IPC.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Wayland
import Quickshell.Io
import qs.config

Singleton {
    id: root
    property bool launcher: false
    property string launcherPrefix: ""  // e.g. ";" opens the launcher in clipboard mode
    property bool admin: false
    property bool sidebar: false
    property bool media: false
    property bool help: false            // the shortcut sheet
    property bool welcome: false         // the first-run welcome (modules/help/Welcome.qml)
    property int welcomeStep: -1         // set over IPC (tests): the welcome goes to that page
    property int prefsPane: 0           // the pane of the NEXTSTEP Preferences window
    property bool dockShown: true        // what the dock last said of itself (IPC: action dockShown; tests)
    property bool taskList: false        // the Task List dialog (WINDOWS 3.1, Ctrl+Esc)
    property bool workspaces: false      // workspace grid switcher: tab/arrows stage a
                                          // selection, enter confirms, click is immediate
    property var targetScreen: null     // screen the last panel was opened from

    // bar popups: "net", "bt", "audio", "shot", "calendar" — one at a time
    property string popup: ""
    // what opened it: "" the bar (or the dock, a shortcut), a panel's id for a panel of your own (ROADMAP 7.2)
    property string popupFrom: ""
    property string _lastClosed: ""
    property string _lastClosedFrom: ""
    property real _lastClosedAt: 0
    property real _sidebarClosedAt: 0

    // "thermoptic camouflage": bar and dock fade out while the session is idle
    // (ext-idle-notify; video players and other idle inhibitors keep them visible)
    readonly property bool ghost: Config.idleFadeSeconds > 0 && idle.isIdle
        && !launcher && !admin && !sidebar && !media && popup === ""
    IdleMonitor {
        id: idle
        enabled: Config.idleFadeSeconds > 0
        timeout: Config.idleFadeSeconds
        respectInhibitors: true
    }

    // ------------------------------------------------------------------ screensaver (modules/osd/Screensaver.qml)
    property bool screensaver: false
    IdleMonitor {
        enabled: Config.screensaverMinutes > 0
        timeout: Math.max(1, Config.screensaverMinutes) * 60
        respectInhibitors: true                                  // a playing video or the sleep lock keeps the screen as it is
        onIsIdleChanged: if (isIdle && !Game.active && !Cinema.active) root.screensaver = true
    }

    // ------------------------------------------------------------------ password dialogs
    // Layer-shell panels sit above every normal window, so a polkit / ksshaskpass / pinentry
    // dialog would open *under* the launcher or admin panel. While one is open those
    // panels step aside (they come back when the dialog closes).
    // Sources: the KWin script reports auth windows instantly (auth-open / auth-close);
    // after we start a privileged command we also poll with kdotool for a while, which
    // works even when the KWin script is not updated.
    property bool authScript: false      // from the KWin script
    property bool authPolled: false      // from kdotool polling
    readonly property bool authPending: Compositor.nativeSession ? Windows.nativeWindows.some(w => /polkit|askpass|pinentry|kwalletd/i.test(w.appId)) : authScript || authPolled
    property real authWatchUntil: 0

    function watchAuth(seconds) {
        authWatchUntil = Math.max(authWatchUntil, Date.now() + (seconds || 90) * 1000)
        if (!Compositor.nativeSession) authPoll.start()
    }
    function authEvent(open) {
        authScript = open
        if (open) watchAuth(120)       // keep checking so a missed "close" cannot hide panels forever
    }

    Timer {
        id: authPoll
        interval: 700
        repeat: true
        triggeredOnStart: true
        onTriggered: {
            if (Date.now() > root.authWatchUntil) {
                stop()
                root.authPolled = false
                root.authScript = false
                return
            }
            if (!authProc.running) authProc.running = true
        }
    }
    Process {
        id: authProc
        command: ["sh", "-c", "command -v kdotool >/dev/null || exit 0; kdotool search --class '[Pp]olkit|[Aa]skpass|[Pp]inentry|kwalletd' 2>/dev/null | head -n 1"]
        stdout: StdioCollector {
            onStreamFinished: {
                const found = text.trim() !== ""
                if (found) root.authWatchUntil = Math.max(root.authWatchUntil, Date.now() + 5000)  // still open: keep watching
                // the script said "closed" but the window is still there (or the other way round): trust what we see
                root.authPolled = found
                if (!found) root.authScript = false
            }
        }
    }

    function closeOverlays() { launcher = false; admin = false; media = false; popup = ""; help = false; welcome = false; workspaces = false; taskList = false; session = false; menu = false; scanner = false; Scan.closeMenu() }
    property bool menu: false             // the menu for everything (modules/launcher/EverythingMenu.qml, Super+Alt+Space)
    // The middle button is the compositor's (it opens the window menu, keys.py): what of the shell's own does something
    // with it says so while the pointer is over it, and a middle click there does that instead.
    property var middleOwner: null
    property var middleAction: null
    function middleHover(owner, over, action) {
        if (over) { middleOwner = owner; middleAction = action }
        else if (middleOwner === owner) { middleOwner = null; middleAction = null }
    }
    property bool scanner: false          // the window scanner (modules/scan/ScanOverlay.qml, Super+I): every window's load on the window
    function toggleScanner() { const v = !scanner; closeOverlays(); sidebar = false; scanner = v }
    property bool dropConsole: false          // the drop-down console (modules/osd/Console.qml, Super+`): not an overlay, it stays put
    function toggleConsole() { dropConsole = !dropConsole }
    function toggleMenu() { const v = !menu; closeOverlays(); sidebar = false; menu = v }
    property bool session: false          // the session screen: lock, sleep, log out, restart, shut down (modules/osd/SessionScreen.qml)
    function toggleSession() { const v = !session; closeOverlays(); sidebar = false; session = v }
    function openWelcome() { closeOverlays(); welcomePage = 0; welcomeSeen = ""; welcome = true }
    property int welcomePage: 0            // the page it stands on, and the pages seen ("0,1,2")
    property string welcomeSeen: ""
    // A preset picked in the welcome loads the whole shell again, and nothing in memory outlives that: the page and the
    // pages seen go into a small file of this session just before, and a shell that finds it fresh goes on from there.
    function keepWelcome() { if (welcome) keptWelcome.setText(JSON.stringify({ page: welcomePage, seen: welcomeSeen, at: Date.now() })) }
    FileView {
        id: keptWelcome
        path: (Quickshell.env("XDG_RUNTIME_DIR") || "/tmp") + "/zoria-welcome"
        blockWrites: true
        printErrors: false
        onLoaded: {
            let o = {}
            try { o = JSON.parse(text()) || {} } catch (e) { return }
            if (!(Date.now() - Number(o.at) < 20000)) return
            setText("{}")
            root.welcomePage = Number(o.page) || 0
            root.welcomeSeen = String(o.seen || "")
            root.welcome = true
        }
    }
    // "try it": the launcher with what was typed there, and the welcome again once the launcher is closed
    property bool welcomeBack: false
    function launcherFromWelcome(words) { welcomeBack = true; closeOverlays(); launcherPrefix = words; launcher = true }
    onLauncherChanged: if (!launcher && welcomeBack) { welcomeBack = false; welcome = true }
    // the first start opens the welcome once the settings are read, in a session of its own (never inside a test unless
    // it asks); kept here so the welcome window itself is built only when it opens (shell.qml)
    readonly property bool firstStart: Settings.loaded && !Config.welcomeDone && Compositor.nativeSession
        && (Quickshell.env("ZORIA_TEST") === null || Quickshell.env("ZORIA_TEST") === "" || Quickshell.env("ZORIA_WELCOME") === "1")
    onFirstStartChanged: if (firstStart) welcomeOpener.start()
    property Timer welcomeOpener: Timer { interval: 1500; onTriggered: if (root.firstStart && !root.welcome) root.openWelcome() }
    function finishWelcome() { welcomeBack = false; welcome = false; if (!Config.welcomeDone) Settings.setConfig("welcomeDone", true) }
    function toggleTaskList() { const v = !taskList; closeOverlays(); taskList = v }
    function toggleHelp() { const v = !help; closeOverlays(); help = v }
    function toggleLauncher() { const v = !launcher; closeOverlays(); launcherPrefix = ""; launcher = v }
    property bool launcherJobs: false // the launcher opens on its jobs
    function openJobs() { closeOverlays(); launcherPrefix = ""; launcherJobs = true; launcher = true }
    function openClipboard() { closeOverlays(); launcherPrefix = ";"; launcher = true }
    function toggleAdmin() { Sysadmin.toggle() }     // the program, or the panel here when it is not built (services/Sysadmin.qml)
    signal switchStep(int d)                 // Alt+Tab list (modules/osd/WindowSwitcher.qml): +1 next, -1 previous
    function toggleWorkspaces() { const v = !workspaces; closeOverlays(); workspaces = v }
    function closeSidebar() {
        if (!sidebar) return
        sidebar = false
        _sidebarClosedAt = Date.now()
    }
    function toggleSidebar() {
        if (sidebar) {
            closeSidebar()
            return
        }
        // A transparent layer surface may receive the press while the bar
        // receives the release. Do not turn that single click into close+open.
        if (Date.now() - _sidebarClosedAt < 250) return
        sidebar = true
    }
    function toggleMedia() { if (!targetScreen) targetScreen = Quickshell.screens[0]; const v = !media; popup = ""; media = v }

    // where the thing a bar popup hangs from is, said by the bar of the screen in use when asked (for the tests: is the
    // popup under it?)
    property var popupAnchor: ({})
    signal anchorAsked(string name)
    function anchorOf(name) { popupAnchor = ({}); anchorAsked(name); return popupAnchor }
    function togglePopup(name, screen, from) {
        from = from || ""
        // a popup that was just dismissed by clicking its own button must not reopen
        if (popup === "" && _lastClosed === name && _lastClosedFrom === from && Date.now() - _lastClosedAt < 250) return
        const same = popup === name && popupFrom === from
        targetScreen = screen
        media = false
        popupFrom = from
        popup = same ? "" : name
    }
    function popupClosed(name) {
        if (popup !== name) return
        _lastClosed = name
        _lastClosedFrom = popupFrom
        _lastClosedAt = Date.now()
        popup = ""
    }
}
