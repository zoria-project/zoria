// Launcher.qml — prompt-style launcher.
//   text        -> one search over applications, open windows, shell commands, arithmetic
//                  and the web; ranked by what you actually use (services/Usage.qml)
//   >           -> command palette: built-in commands (">kill firefox", ">ping 1.1.1.1", ...)
//                  or any shell command; runs in the background, output shows right here
//                  (interactive commands like pacman/ssh/htop go to the admin panel TTY)
//   ;text       -> clipboard history (Enter copies, Shift+Del removes, ";clear" wipes)
//   :admin      -> panels (:admin :control :tapedeck :dragnet :hourglass :scribe :sonar :siphon :almanac
//                  :tuner — the plain words :media :browser :gallery :timer :notes :netmon :downloads :sched work too)
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Wayland
import qs.config
import qs.services
import qs.components
import "../../components/arcana.js" as Arcana
import "links.js" as Links
import "keep.js" as Keep

PanelWindow {
    id: root
    screen: Ui.targetScreen || Quickshell.screens[0]

    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    visible: rev.shown                         // stays while it glides away (components/Reveal.qml)
    readonly property bool opened: Ui.launcher && !Ui.authPending
    // the menu rises from the panel it belongs to (or grows in the middle, for the palette); the screen dims with it
    Reveal {
        id: rev
        open: root.opened
        edge: root.fullscreenMode || !root.cornerMode ? "center" : root.cornerAtBottom ? "bottom" : "top"
        distance: 22
    }

    WlrLayershell.namespace: "zoria-launcher"
    BackgroundEffect.blurRegion: root.glassStart && !carry.out ? startGlass.blurRegion : null
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: opened ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

    // a file on its way out of the list: nothing of the launcher is seen, and the pointer goes through it (Carry.qml)
    property alias carry: carry
    Carry { id: carry }
    contentItem.opacity: carry.out ? 0 : 1
    mask: carry.out ? nowhere : null
    Region { id: nowhere }

    // spoken words (services/Voice.qml) go in where the cursor is, and wait for your Enter; the passwords take none
    Binding { target: Voice; property: "launcherDeaf"; value: root.locketMode }
    function spoken(words) {
        const i = root.classicHome ? classicSearch : input, before = i.text.slice(0, i.selectionStart)
        const said = (before === "" || /\s$/.test(before) ? "" : " ") + words.replace(/\.$/, "")        // a search has no full stop
        i.remove(i.selectionStart, i.selectionEnd)
        i.insert(i.cursorPosition, said)
        if (i !== input) { input.text = i.text; input.cursorPosition = input.text.length }
    }
    function speaking(ev) {                       // Esc throws it away, Enter ends it: neither is the launcher's then
        if (ev.key === Qt.Key_Escape) Voice.drop()
        else if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) Voice.finish()
        else return false
        ev.accepted = true
        return true
    }
    Connections { target: Voice; function onSaid(words) { root.spoken(words) } }

    // what is asked: the typed text, after "~/Folder<TAB>" when the search is inside a folder (FolderLabel.qml)
    property string query: ""
    property string folder: ""
    function ask() { query = folder === "" ? input.text : folder + "\t" + input.text }
    onFolderChanged: ask()
    function write(text) { folder = ""; input.text = text }
    function enterFolder(path, words) {
        if (/[\t\n]/.test(path)) return
        folder = path                              // before the text: the query is never empty meanwhile
        input.text = words
        input.cursorPosition = words.length
        if (classicHome) classicSearch.text = words
    }
    function leaveFolder() { folder = "" }
    // TRAWL is asked for tabs and bookmarks with these words; not for a command, a link or a path
    readonly property string forTrawl: !opened || /^[>:;*?\/~]/.test(query.trim()) || Links.isLink(query.trim()) ? "" : query.trim().toLowerCase()
    onForTrawlChanged: Trawl.look(forTrawl)
    // and the home folder for files so named, one folder of it, or the folders a typed path may become
    readonly property string forFiles: !opened ? "" : folder !== "" ? folder + "\t" + words
        : /^\s*~\//.test(query) ? query.replace(/^\s+/, "").replace(/\t/g, " ") : forTrawl.replace(/\t/g, " ")
    readonly property string words: folder === "" ? "" : query.slice(folder.length + 1).trim().toLowerCase().replace(/\t/g, " ")
    onForFilesChanged: FileFinder.look(forFiles)
    Connections {
        target: FileFinder
        function onLabelled(path) {                // "~/Notes moon", typed by hand
            const t = input.text.replace(/^\s+/, "")
            if (root.opened && root.folder === "" && t.slice(0, path.length + 1).toLowerCase() === path.toLowerCase() + " ") root.enterFolder(path, t.slice(path.length + 1))
        }
    }
    Connections { target: Ui; function onLauncherChanged() { if (!Ui.launcher) FileFinder.stop() } }
    property int current: 0
    property bool showJob: false        // output pane instead of results
    // A freshly launched command may open its live output automatically, but
    // that pane must not linger after the command exits (including ^C/130).
    // Explicitly opening >jobs leaves this at 0, so finished history can still
    // be inspected on purpose.
    property int autoJobId: 0
    property bool allPrograms: false
    // The Apps tab of the search-and-apps launcher (PORCELAIN): a grid of every application instead of the ranked list.
    property bool appsView: false
    readonly property bool nbHome: nextMode && plasmaHome       // ColumnBrowser.qml
    readonly property bool appsTabOn: Config.launcherAppsTab && Config.launcherStyle === "palette" && !showJob && query.trim() === ""
    property string selectedCategory: ""
    property int classicCurrent: 0
    property string plasmaCategory: "FAVORITES"
    property int plasmaCurrent: 0

    function iconPathFor(name, cls) {
        return Icons.resolve(name, cls || "")
    }
    onShowJobChanged: Qt.callLater(() => {
        if (root.showJob) jobsPane.focusOutput()
        else {
            root.autoJobId = 0
            input.forceActiveFocus()
        }
    })

    Connections {
        target: Jobs
        function onChanged() {
            if (!root.showJob || root.autoJobId <= 0) return
            const job = Jobs.jobs.find(j => j.id === root.autoJobId)
            if (!job || !job.running) root.showJob = false
        }
    }

    readonly property bool separateDock: Config.desktopLayout === "panel+dock" || Config.desktopLayout === "separate"
    readonly property bool integratedPanel: Config.desktopLayout === "panel" || Config.desktopLayout === "bottom-panel"
    // one column gone into level by level (LookingGlassLauncher.qml): LOOKING GLASS's, and "descent", GHOST's (the user's
    // pick, 2026-12-22): small, in the middle, and every level gone into leaves its outline behind the column
    readonly property bool descentMode: Config.launcherStyle === "descent" && !showJob
    readonly property bool lgMode: (Config.launcherStyle === "looking-glass" || descentMode) && !showJob
    readonly property int found: descentMode && lgLoader.item ? lgLoader.item.activeList.length : results.length
    readonly property int levels: descentMode && lgLoader.item ? lgLoader.item.pathStack.length : 0
    readonly property int levelStep: Theme.px(14)
    readonly property real descentRest: header.implicitHeight + 38 + descentFoot.implicitHeight + 3 * Theme.gap + 2 * (Theme.pad + 4)    // all but the list
    readonly property real descentTop: safeTop + Math.max(0, (safeHeight - descentRest - 12 * Theme.px(35)) / 2)      // the column's top stays where it is, however long the level
    // the plain start menu (CascadeMenu.qml): shown in place of the card until something is typed (or Run… is picked)
    property bool cascadeTyped: false
    readonly property bool cascadeMode: Config.launcherStyle === "cascade" && !showJob && !cascadeTyped && query.trim() === ""
    function typeFromMenu(text) { cascadeTyped = true; folder = ""; input.text = text; query = text; input.forceActiveFocus(); input.cursorPosition = input.text.length }
    readonly property bool ccMode: Config.launcherStyle === "deck" && !showJob
    readonly property bool richMode: lgMode || ccMode
    // GHOST: a part of the window beside the list says who the selected result is (IdentCard.qml). Not for the lists that need the whole
    // width (commands, the clipboard, passwords, panels), nor in a window too narrow for both.
    readonly property bool scanMode: Config.launcherScan && Config.launcherStyle === "palette" && !cornerMode && !showJob
        && !/^[>:;*?]/.test(query.trim()) && !(appsTabOn && appsView) && Config.launcherWidth >= 600
    // it opens with you on it, when asked to (Config.launcherScanShows): until something is typed or another row is picked
    property bool picked: false
    readonly property bool meFirst: Config.launcherScanShows !== "icon" && scanMode && query.trim() === "" && !picked
    onCurrentChanged: if (current > 0) picked = true
    readonly property bool attacheMenu: Config.launcherStyle === "attache"
        || (Config.launcherStyle === "menu" && ["ATTACHE", "BENTO", "MEMO"].includes(Config.presetName))
    readonly property bool plasmaMode: attacheMenu || Config.launcherStyle === "menu"
    readonly property bool fullscreenMode: Config.launcherStyle === "grid"
    readonly property bool cornerMode: !fullscreenMode && !richMode && (!separateDock || Config.launcherStyle !== "palette" || Config.launcherAnchored) && Config.launcherCorner !== "center"
    readonly property bool classicMode: Config.launcherStyle === "two-pane"
    readonly property bool nextMode: Config.launcherStyle === "columns"
    property alias inputField: input
    readonly property bool cornerAtBottom: Config.barPosition === "bottom"
    readonly property int panelRoom: (Config.barHeight
        + 2 * Config.barInset
        + Theme.shadow) + 8
    readonly property real safeTop: Config.barPosition === "top" ? panelRoom : 6
    // a bar on the left or right edge (ROADMAP 7.2): the corner menu stands beside it
    readonly property int leftRoom: Config.barPosition === "left" ? DeskWidgets.barKeeps : 0
    readonly property int rightRoom: Config.barPosition === "right" ? DeskWidgets.barKeeps : 0
    readonly property real dockRoom: separateDock && Config.dockStyle !== "none" && Config.dockStyle !== "nextstep"
        ? Config.dockIconSize * Math.max(1, Config.dockHoverScale) + 30
          + (Config.dockLabels ? Theme.fontSmall + 4 : 0) + Config.barMargin : 0
    readonly property real safeBottom: (cornerAtBottom ? panelRoom : 6) + dockRoom
    readonly property real safeHeight: Math.max(1, height - safeTop - safeBottom)
    readonly property int cornerGap: 6
    // the corner menu lines up with a floating tonal panel's edge (barMargin + shadow), else 6 px from the screen's
    readonly property int cornerInset: Theme.tonal && Config.barInset > 0 ? Config.barInset + Theme.shadow : 6
    // AERO start menu: glass frame, opaque white programs pane, dark-glass places pane.
    readonly property bool glassStart: classicHome && Config.surfaceStyle === "glass"
    // on a dark palette the glass menu's left pane is dark glass with light ink, not the model's white sheet (the user,
    // 2026-12-10: it jumped out of a dark desktop)
    readonly property bool glassDark: glassStart && Theme.lightInk
    readonly property color paneInk: glassDark ? "#f1f7fc" : "#1e1e1e"
    readonly property bool classicHome: classicMode && !/^[>:;]/.test(query.trim()) && !showJob
    readonly property bool plasmaHome: (plasmaMode || fullscreenMode || nextMode) && query.trim() === "" && !showJob

    onClassicHomeChanged: if (visible && classicHome) Qt.callLater(() => {
        classicSearch.text = input.text
        classicSearch.forceActiveFocus()
    })

    // Every application, as plain data. Not a binding: Quickshell reads all .desktop files again whenever anything changes
    // in ~/.local/share itself (it waits there for a folder that is missing), and says so once for every application. A
    // binding made the list, its categories and the menus anew more than a hundred times for each such reading: a third
    // of a processor, all day, with the launcher closed (2026-12-23). So: once, a moment after the last word, and what
    // hangs on the list hears of it only when something in it is different.
    property var apps: []
    property string appsSeen: ""
    property int appsMade: 0      // how often, for tests
    function readApps() {
        const list = (DesktopEntries.applications.values || [])
            .filter(e => e && e.id)
            .map(e => ({ id: String(e.id), name: String(e.name || e.id), icon: String(e.icon || ""),
                        genericName: String(e.genericName || ""), comment: String(e.comment || ""),
                        keywords: Array.from(e.keywords || []), categories: Array.from(e.categories || []) }))
            .sort((a, b) => a.name.localeCompare(b.name))
        const seen = JSON.stringify(list)
        if (seen === appsSeen) return
        appsSeen = seen
        appsMade++
        apps = list
    }
    Connections { target: DesktopEntries.applications; function onValuesChanged() { appsLater.restart() } }
    Timer { id: appsLater; interval: 300; onTriggered: root.readApps() }
    Component.onCompleted: readApps()

    readonly property var categoryDefs: [
        { label: "ACCESSORIES", keys: ["Utility", "ConsoleOnly"] },
        { label: "DEVELOPMENT", keys: ["Development"] },
        { label: "EDUCATION", keys: ["Education", "Science"] },
        { label: "GAMES", keys: ["Game"] },
        { label: "GRAPHICS", keys: ["Graphics"] },
        { label: "INTERNET", keys: ["Network", "WebBrowser", "Email", "Chat"] },
        { label: "MULTIMEDIA", keys: ["AudioVideo", "Audio", "Video"] },
        { label: "OFFICE", keys: ["Office"] },
        { label: "SETTINGS", keys: ["Settings"] },
        { label: "SYSTEM", keys: ["System"] }
    ]

    // a glyph for each category (the tonal launcher shows one before the name)
    function categoryGlyph(label) {
        const m = { "FAVORITES": 0xF04CE, "ALL APPLICATIONS": 0xF003B, "ACCESSORIES": 0xF1064, "DEVELOPMENT": 0xF0169, "EDUCATION": 0xF0474,
                    "GAMES": 0xF0297, "GRAPHICS": 0xF03D8, "INTERNET": 0xF01E7, "MULTIMEDIA": 0xF075A, "OFFICE": 0xF0219, "SETTINGS": 0xF0493,
                    "SYSTEM": 0xF0AAB, "OTHER": 0xF01D8 }
        return Theme.g(m[label] || 0xF0614)
    }
    function categoryFor(entry) {
        const cats = entry && entry.categories ? entry.categories : []
        for (const def of categoryDefs)
            for (const key of def.keys)
                if (cats.indexOf(key) >= 0) return def.label
        return "OTHER"
    }

    readonly property var categoryGroups: {
        const out = []
        for (const def of categoryDefs) {
            const members = apps.filter(e => categoryFor(e) === def.label)
            if (members.length > 0) out.push({ label: def.label, count: members.length })
        }
        const other = apps.filter(e => categoryFor(e) === "OTHER")
        if (other.length > 0) out.push({ label: "OTHER", count: other.length })
        return out
    }

    readonly property var pinnedApps: {
        const out = []
        for (const id of (Pins.current || [])) {
            const key = String(id).replace(/\.desktop$/, "")
            const entry = apps.find(e => e.id.replace(/\.desktop$/, "") === key)
            if (entry && out.indexOf(entry) < 0) out.push(entry)
        }
        return out
    }

    readonly property var plasmaCategories: [{ label: "FAVORITES", count: pinnedApps.length }, { label: "ALL APPLICATIONS", count: apps.length }]
        .concat(categoryGroups)
    readonly property var plasmaApps: plasmaCategory === "FAVORITES" ? pinnedApps
        : plasmaCategory === "ALL APPLICATIONS" ? apps
        : apps.filter(e => categoryFor(e) === plasmaCategory)

    readonly property var classicItems: {
        if (query.trim() !== "") return results
        if (!allPrograms)
            return pinnedApps.map(e => ({ kind: "app", name: e.name, entry: e }))
        return categoryGroups.map(g => ({ kind: "category", name: g.label, count: g.count }))
    }
    // the two-pane menu's height: what the places pane and the pins need (room for five rows at least, for the
    // categories of All Programs), never more than 470; a few pins no longer leave an empty white well. The glass one
    // keeps 400 at least (the user, 2026-12-19: "a bit taller, between the new and the old"), so it still reads as a menu
    readonly property real classicNeed: {
        const frame = glassStart ? 14 : 2 * (Theme.pad + 4)
        const left = Math.max(5, pinnedApps.length) * 42 + 4 + 2 + 30 + 2 + 34
        const right = (classicPlaces ? classicPlaces.implicitHeight : 0) + 24
        return Math.min(470, Math.max(Math.max(left, right) + frame, glassStart ? 400 : 0))
    }
    readonly property var classicCategoryApps: apps.filter(e => categoryFor(e) === selectedCategory)

    readonly property bool clipMode: query.startsWith(";")
    readonly property bool paletteMode: query.startsWith(">")
    readonly property bool noxMode: query.startsWith("?") && Nox.offered("launcher")      // a question or a task for NOX, on purpose
    readonly property bool locketMode: query.startsWith("*")      // LOCKET's passwords: Enter copies one, Shift+Enter the login
    onLocketModeChanged: if (locketMode) Locket.refreshSoon()
    onClipModeChanged: if (clipMode) Clipboard.refresh()

    // ------------------------------------------------------------------ command palette
    // arg: placeholder when the command takes an argument (optional: may be left empty);
    // cmd(arg) -> shell command, js(arg) -> in-shell action, tty -> run in the admin terminal
    function sq(s) { return "'" + String(s).replace(/'/g, "'\\''") + "'" }
    readonly property var palette: [
        { name: "reload",       desc: "reload the shell",                        js: () => ShellLock.reload(true) },
        { name: "admin",        desc: "open the sysadmin panel",                 js: () => Ui.toggleAdmin() },
        { name: "tty",          arg: "command", desc: "run in your SHELL pane of the admin panel", tty: true, cmd: a => a },
        { name: "lock",         desc: "lock the screen",                         js: () => Compositor.lock() },
        { name: "bug",          arg: "what happened", optional: true, desc: "save a bug report: screen, logs, versions → ~/zoria-bugs",
          js: a => Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/bug-report.sh"), "--after", "0.8"].concat(a ? [a] : [])) },
        { name: "suspend",      exact: true, desc: "suspend to RAM",                          cmd: () => "systemctl suspend" },
        { name: "hibernate",    exact: true, hibernate: true, desc: "suspend to disk",        js: () => Compositor.hibernate() },
        { name: "logout",       exact: true, desc: "end this session",                        js: () => Compositor.logout() },
        { name: "reboot",       exact: true, desc: "restart the machine",                     cmd: () => "systemctl reboot" },
        { name: "poweroff",     exact: true, desc: "shut down",                               cmd: () => "systemctl poweroff" },
        { name: "kill",         arg: "process", desc: "terminate processes by name (SIGTERM)", cmd: a => "pkill -e -- " + sq(a) + " || echo 'no process named like that'" },
        { name: "kill9",        arg: "process", desc: "force-kill processes by name (SIGKILL)", cmd: a => "pkill -9 -e -- " + sq(a) + " || echo 'no process named like that'" },
        { name: "ps",           arg: "filter", optional: true, desc: "processes by memory, optional filter", cmd: a => "ps -eo pid,user,%cpu,%mem,rss,comm --sort=-%mem | " + (a ? "grep -i -- " + sq(a) : "head -n 25") },
        { name: "night",        desc: "toggle night light",                      js: () => Display.toggleNight() },
        { name: "wifi",         arg: "on|off", optional: true, desc: "wifi radio",               cmd: a => "nmcli radio wifi " + (a === "off" ? "off" : "on") + " && nmcli radio wifi" },
        { name: "bt",           arg: "on|off", optional: true, desc: "bluetooth power",          cmd: a => "bluetoothctl power " + (a === "off" ? "off" : "on") },
        { name: "ip",           desc: "addresses and default route",             cmd: () => "ip -brief addr; echo; ip route show default" },
        { name: "pubip",        desc: "public IP address",                       cmd: () => "curl -fsS --max-time 5 https://ifconfig.me; echo" },
        { name: "ping",         arg: "host", optional: true, desc: "ping a host 4 times",        cmd: a => "ping -c 4 -W 2 -- " + sq(a || "1.1.1.1") },
        { name: "trace",        arg: "host", optional: true, desc: "traceroute (ASCII path)",    cmd: a => sq(Quickshell.shellPath("bin/zoria-helper")) + " netmap trace " + sq(a || "1.1.1.1") },
        { name: "netmap",       desc: "who talks to whom right now",             cmd: () => sq(Quickshell.shellPath("bin/zoria-helper")) + " netmap map" },
        { name: "dns",          arg: "name", optional: true, desc: "resolve a name",             cmd: a => "resolvectl query -- " + sq(a || "archlinux.org") + " 2>&1 || getent ahosts " + sq(a) },
        { name: "flushdns",     desc: "flush systemd-resolved caches",           cmd: () => "resolvectl flush-caches && echo flushed" },
        { name: "pipewire",     desc: "restart pipewire + wireplumber",          cmd: () => "systemctl --user restart pipewire pipewire-pulse wireplumber && echo restarted" },
        { name: "plasmashell",  kde: true, desc: "restart plasmashell (wallpaper/desktop)",  cmd: () => "systemctl --user restart plasma-plasmashell && echo restarted" },
        { name: "failed",       desc: "failed systemd units",                    cmd: () => "systemctl --failed --no-pager; systemctl --user --failed --no-pager" },
        { name: "errors",       desc: "errors in this boot's journal",           cmd: () => "journalctl -b -p 3 --no-pager | tail -n 40" },
        { name: "df",           desc: "disk usage",                              cmd: () => "df -h -x tmpfs -x devtmpfs -x efivarfs" },
        { name: "updates",      desc: "pending package updates",                 cmd: () => "checkupdates 2>/dev/null || echo 'checkupdates not available (pacman-contrib)'" },
        { name: "update",       desc: "full system upgrade (in the admin SHELL pane)",         tty: true, cmd: () => "sudo pacman -Syu" },
        { name: "clipclear",    desc: "wipe clipboard history",                  js: () => Clipboard.clear() },
        { name: "rec",          arg: "region | screen | window | stop", optional: true,
          desc: "screen recording — the REC chip on the bar stops it too", js: a => Rec.command(a) },
        { name: "gif",          arg: "file · or empty for the last recording · [start] [seconds]", optional: true,
          desc: "turn a recording into a GIF (ffmpeg, own palette)", js: a => Rec.gifCommand(a) },
        { name: "shot",         desc: "screenshot region to clipboard",          cmd: () => "sleep 0.3; sh " + sq(Quickshell.shellPath("scripts/screenshot.sh")) + " region-clip " + sq(Config.screenshotDir) + " 0" },
        { name: "snapshots",    desc: "admin: system snapshots (snapper) — take one, see changes, roll back",
          js: () => { Ui.launcher = false; Sysadmin.open("snapshots") } },
        { name: "webapp",       arg: "NAME URL · rm NAME · (nothing: list)", optional: true,
          desc: "a web site as its own application: launcher entry, window without browser bars",
          cmd: a => { const w = sq(Quickshell.shellPath("bin/zoria-helper")) + " webapp"; const t = String(a || "").trim()
                      if (t === "") return w + " list"
                      const parts = t.split(/\s+/)
                      if (parts[0] === "rm" || parts[0] === "remove") return w + " rm " + sq(parts.slice(1).join(" "))
                      if (parts.length < 2) return "echo 'usage: >webapp NAME URL'"
                      return w + " add " + sq(parts.slice(0, -1).join(" ")) + " " + sq(parts[parts.length - 1]) + " && echo 'added: find it in the launcher'" } },
        { name: "screensaver",  desc: "start the screensaver now", js: () => { Ui.launcher = false; Ui.screensaver = true } },
        { name: "ocr",          desc: "read the text in a screen region onto the clipboard (tesseract)", js: () => Shortcuts.run("shot:ocr") },
        { name: "diag",         desc: "admin: diagnostics (temps, fans, cores, gpu, battery)", js: () => Sysadmin.open("diag") },
        { name: "timer",        arg: "25m / 1h30 / 12:30", optional: true, desc: "HOURGLASS — timer; with an argument starts a countdown", js: a => { if (a) Timers.addText(a, ""); Panels.setOpen("timer", true) } },
        { name: "theme",        arg: "next | prev | gruvbox | nord | mocha | tokyo | rose pine | everforest | paper | wallpaper", optional: true,
          desc: "colour pack — only the palette, the rest of the look stays", js: a => Themes.command(a) },
        { name: "wall",         arg: "random | path | theme", optional: true,
          desc: "wallpaper — random one from your folder, or the palette from the current one", js: a => Wallpaper.command(a) },
        { name: "keys",         desc: "the shortcut sheet — every key this desktop answers to", js: () => Ui.toggleHelp() },
        { name: "welcome",      desc: "the welcome: a look, a wallpaper, how it works and why, what is missing", js: () => Ui.openWelcome() },
        { name: "settings",     desc: "TUNER — settings, theme, shortcuts", js: () => Panels.setOpen("cfg", true) },
        // STRATA's checklist from here (ROADMAP 76): "todo call the bank 14:30", "todo tomorrow renew the passport"
        { name: "todo",         arg: "[tomorrow] what [14:30]", desc: "STRATA — put a task on today's checklist (or tomorrow's); a time at the end reminds", js: a => root.addTask(a) },
        { name: "quick",        arg: "list | hide NAME | show NAME | toggle NAME", optional: true,
          desc: "show or hide one quick toggle in CONTROL", js: a => Settings.quickCommand(a) },
        { name: "blocks",       desc: "COMMANDS — edit custom blocks shown in CONTROL", js: () => Panels.setOpen("commands", true) },
        { name: "commands",     desc: "COMMANDS — add, order and remove CONTROL blocks", js: () => Panels.setOpen("commands", true) },
        { name: "game",         desc: "GAME — effects off, performance profile, nothing interrupts", js: () => Game.toggle() },
        { name: "cinema",       desc: "SEANS — cinema mode: DND, no CRT, panels away, no sleep", js: () => Cinema.toggle() },
        { name: "cart",         desc: "CART — the couch screen: games, music, video and pictures for a gamepad", js: () => { Ui.launcher = false; Cart.open() } },
        { name: "remind",       arg: "18:30 call mum / 25m stretch", desc: "reminder — notification at that time",
          js: a => Reminders.addLine(a) },
        { name: "notes",        desc: "SCRIBE — markdown scratchpad",            js: () => Panels.setOpen("notes", true) },
        { name: "media",        desc: "TAPEDECK — media center",                  js: () => Panels.setOpen("media", true) },
        { name: "web",          arg: "url or search", optional: true, desc: "TRAWL — browser; opens the page or a search", js: a => Panels.run("web", a ? ["--open", a] : ["--show"]) },
        { name: "music",        arg: "file", optional: true, desc: "LACQUER — the music player: your library, playlists and equaliser; plays the argument", js: a => Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/app.sh"), "music"].concat(a ? [a] : [])) },
        { name: "netmon",       desc: "FATHOM — live network monitor",             js: () => Panels.setOpen("net", true) },
        { name: "dl",           arg: "url", optional: true, desc: "SIPHON — downloads; a link adds it to the queue", js: a => { if (a) Downloads.add(a, "auto"); Panels.setOpen("dl", true) } },
        { name: "sched",        desc: "ALMANAC — systemd timers and cron",        js: () => Panels.setOpen("sched", true) },
        { name: "jobs",         desc: "background jobs, builds and virtual machines",                    jobs: true },
        { name: "clearjobs",    desc: "forget finished jobs",                    js: () => Jobs.clearFinished() }
    ].filter(c => (!c.kde || !Compositor.nativeSession) && (!c.hibernate || Compositor.canHibernate))   // KDE-only commands outside KDE; hibernate where the machine can

    // ------------------------------------------------------------------ matching
    // 0 = no match; a name you start typing beats a name that merely contains the letters
    function fuzzy(hay, needle) {
        if (needle === "") return 10
        const h = String(hay).toLowerCase()
        if (h === needle) return 120
        if (h.startsWith(needle)) return 100
        const words = h.split(/[\s\-_.:/]+/)
        for (const w of words) if (w.startsWith(needle)) return 80
        if (h.indexOf(needle) >= 0) return 60
        let i = 0
        for (let c = 0; c < h.length && i < needle.length; c++) if (h.charAt(c) === needle.charAt(i)) i++
        return i === needle.length ? 35 : 0
    }

    // ------------------------------------------------------------------ arithmetic
    // "2+2*3", "1024/16", "(5+3)^2" — no eval, just a small recursive descent parser
    function calc(src) {
        const s = String(src).replace(/\s+/g, "")
        if (s === "" || !/^[-+*/%^().0-9]+$/.test(s)) return null
        if (!/[-+*/%^]/.test(s) || !/[0-9]/.test(s)) return null
        let i = 0
        function peek() { return s.charAt(i) }
        function atom() {
            if (peek() === "(") { i++; const v = sum(); if (peek() === ")") i++; return v }
            if (peek() === "-") { i++; return -atom() }
            if (peek() === "+") { i++; return atom() }
            let j = i
            while (j < s.length && /[0-9.]/.test(s.charAt(j))) j++
            if (j === i) return NaN
            const v = parseFloat(s.slice(i, j))
            i = j
            return v
        }
        function power() {
            let v = atom()
            while (peek() === "^") { i++; v = Math.pow(v, atom()) }
            return v
        }
        function product() {
            let v = power()
            while (peek() === "*" || peek() === "/" || peek() === "%") {
                const op = s.charAt(i++)
                const r = power()
                v = op === "*" ? v * r : op === "/" ? v / r : v % r
            }
            return v
        }
        function sum() {
            let v = product()
            while (peek() === "+" || peek() === "-") {
                const op = s.charAt(i++)
                const r = product()
                v = op === "+" ? v + r : v - r
            }
            return v
        }
        const v = sum()
        if (i !== s.length || !isFinite(v)) return null
        return Math.round(v * 1e9) / 1e9
    }

    readonly property var results: {
        if (clipMode) {
            const f = query.slice(1).trim().toLowerCase()
            if (f === "clear") return [{ kind: "clipclear", name: "CLEAR CLIPBOARD HISTORY (" + Clipboard.items.length + " entries)" }]
            return Clipboard.items
                .filter(i => f === "" || i.text.toLowerCase().indexOf(f) >= 0)
                .map(i => ({ kind: "clip", name: i.text, id: i.id, image: !!i.image }))
        }
        if (noxMode) {
            const q = query.slice(1).trim()
            return [{ kind: "nox", name: q === "" ? "Ask NOX: type a question or a task, then Enter" : "Ask NOX: " + q, q: q }]
        }
        if (locketMode) {
            // names, logins and sites only: the passwords themselves never come this way (services/Locket.qml)
            return Locket.find(query.slice(1)).slice(0, 60)
                .map(i => ({ kind: "locket", name: i.label + (i.user ? "  ·  " + i.user : "") + (i.locked ? "  · locked" : ""), item: i }))
        }
        if (paletteMode) {
            // Some entry points already prefill `>` in the input. Be tolerant
            // when the user types another one, instead of passing it to the
            // shell where it becomes an output-redirection operator.
            const raw = query.replace(/^>+\s*/, "")
            const trimmed = raw.trim()
            const sp = trimmed.search(/\s/)
            const word = (sp < 0 ? trimmed : trimmed.slice(0, sp)).toLowerCase()
            const arg = sp < 0 ? "" : trimmed.slice(sp + 1).trim()
            const out = []
            for (const p of palette) {
                // while typing the argument only the exact command stays
                const ok = sp < 0 ? (word === "" || p.name.startsWith(word) || (word.length > 1 && p.name.indexOf(word) >= 0)) : p.name === word
                if (ok) out.push({ kind: "palette", name: p.name, entry: p, arg: arg })
            }
            out.sort((a, b) => (b.name === word) - (a.name === word) || (b.name.startsWith(word)) - (a.name.startsWith(word)))
            if (trimmed !== "" && !(out.length > 0 && out[0].name === word && sp < 0 && !out[0].entry.arg))
                out.push({ kind: "cmd", name: trimmed, cmd: trimmed })
            return out
        }
        if (folder !== "") return insideFolder()
        const raw = query.trim()
        const q = raw.toLowerCase()
        if (q.startsWith(":")) {
            return [
                { kind: "special", name: ":admin   — admin panel", act: "admin" },
                { kind: "special", name: ":control — control center", act: "sidebar" }
            ].concat(Panels.list.map(p => ({
                kind: "special",
                name: Theme.g(p.glyph) + "  " + p.label.padEnd(10, " ") + "  " + p.hint + (Panels.isOpen(p.key) ? "   · open" : ""),
                find: ":" + p.label.toLowerCase(),
                alias: ":" + p.alias,
                act: "panel", panel: p.key
            }))).concat([
                { kind: "special", name: ":reload  — reload shell", act: "reload" }
            ]).filter(s => q === ":" || (s.find || s.name).indexOf(q) === 0 || (s.alias && s.alias.indexOf(q) === 0))
        }
        if (Links.isLink(raw)) return Links.results(raw)
        // ---------------- one search over everything
        const hits = [], marks = []

        // arithmetic first: it is never what you meant unless it parses
        const c = calc(raw)
        if (c !== null) hits.push({ kind: "calc", name: raw + "  =  " + c + "      [Enter copies]", value: String(c), s: 400 })

        // applications
        for (const e of apps) {
            let sc = fuzzy(e.name || "", q)
            if (sc === 0 && q !== "") {
                const extra = ((e.genericName || "") + " " + (e.comment || "") + " " + (e.keywords || []).join(" ")).toLowerCase()
                if (extra.indexOf(q) >= 0) sc = 25
            }
            if (sc === 0) continue
            const uid = "app:" + e.name
            hits.push({ kind: "app", name: e.name, entry: e, uid: uid, s: sc + 6 + Math.min(60, Usage.score(uid) * 12) })
        }

        // open windows — switch to one by its title
        if (q !== "") {
            for (const w of Windows.windows) {
                const t = Windows.titles[w.id] || w.cls
                const sc = Math.max(fuzzy(t, q), fuzzy(w.cls, q) - 10)
                if (sc < 35) continue
                hits.push({ kind: "window", name: "⇱  " + t + "   [" + w.cls + "]", id: w.id, s: sc + 4 })
            }
        }

        // TRAWL's open tabs, by their title; its bookmarks come after everything else, so one that arrives late moves
        // nothing under the hand (ROADMAP 216). A tab in front is its window's title already: that one is not said twice
        if (q.length >= 2) {
            const has = t => q.split(/\s+/).every(w => (t.title + " " + t.url).toLowerCase().indexOf(w) >= 0)
            const said = hits.filter(h => h.kind === "window").map(h => String(Windows.titles[h.id] || ""))
            Trawl.found.filter(has).forEach((t, i) => {
                const tab = t.kind === "tab"
                if (tab && said.includes(t.title + " — TRAWL")) return
                const row = { kind: "trawl", name: Theme.g(tab ? 0xF059F : 0xF00C0) + "  " + t.title + "   · " + (tab ? "open tab" : t.host), page: t }
                if (tab) hits.push(Object.assign(row, { s: Math.max(40, fuzzy(t.title, q)) + 2 })); else marks.push(row)
            })
        }

        // the panels, by name, by short name or by what they are for (the same list as ":" and every other launcher)
        const panelNames = [], panelWords = []
        if (q.length >= 2) {
            for (const p of Panels.list) {
                let sc = Math.max(fuzzy(p.label || "", q), fuzzy(p.alias || "", q))
                if (sc < 35 && q.length >= 3 && String(p.desc || "").toLowerCase().indexOf(q) >= 0) sc = 35
                if (sc < 35) continue
                panelNames.push(String(p.label))
                panelWords.push(String(p.alias || ""))
                hits.push({ kind: "special", name: Theme.g(p.glyph) + "  " + p.label + "   " + p.hint + (Panels.isOpen(p.key) ? "   · open" : ""), act: "panel", panel: p.key, s: sc + 8 })
            }
        }

        // STRATA's open tasks, by their words: Enter opens the day one is on (ROADMAP 76)
        if (q.length >= 3) {
            for (const t of Duties.tasks) {
                if (t.done || String(t.text).toLowerCase().indexOf(q) < 0) continue
                const when = t.day === "" || t.day === Journal.today ? "today" : Qt.formatDate(Journal.dateOf(t.day), "ddd d MMM")
                hits.push({ kind: "special", name: Theme.g(0xF0328) + "  " + t.text + "   · to do, " + when + (t.at ? " " + t.at : ""), act: "task", day: t.day || Journal.today, s: 38 })
            }
        }

        // built-in commands (the > palette, searchable without the prefix)
        if (q !== "") {
            for (const p of palette) {
                // that panel is in the list already: the command is named as the panel's plain word, or says its name first
                if (panelWords.indexOf(p.name) >= 0 || panelNames.some(n => p.desc.indexOf(n + " ") === 0)) continue
                let sc = fuzzy(p.name, q)
                if (sc === 0 && q.length >= 3 && p.desc.toLowerCase().indexOf(q) >= 0) sc = 30
                if (sc < 30) continue
                const uid = "cmd:" + p.name
                hits.push({ kind: "palette", name: p.name, entry: p, arg: "", uid: uid,
                            s: sc - 4 + Math.min(40, Usage.score(uid) * 10) })
            }
        }

        hits.sort((a, b) => b.s - a.s || String(a.name).localeCompare(String(b.name)))
        const most = Math.max(10, Config.launcherResults), out = hits.slice(0, most)

        // the order is the user's (2026-12-22): applications and all else that is open or built in, then files, then the web
        if (q.length >= 2 && forTrawl !== "") {
            for (const f of FileFinder.found) {
                if (f.name.toLowerCase().indexOf(q) < 0) continue           // the answer to the letter before
                out.push(fileRow(f, f.place))
            }
            if (FileFinder.more > 0 && FileFinder.index && FileFinder.answered === q)
                out.push({ kind: "more", name: Theme.g(0xF01D8) + "  " + FileFinder.more + " more in INDEX", q: raw })
        }
        out.push(...marks.slice(0, Math.max(0, most - hits.length)))
        if (raw.startsWith("/") || raw.startsWith("~/")) {
            const go = { kind: "path", name: "open  " + raw, path: raw }
            const may = raw.startsWith("~/") ? FileFinder.found.filter(f => f.dir && (f.place + "/" + f.name).toLowerCase().startsWith(q)).map(f => fileRow(f, f.place)) : []
            out.push(...(raw.endsWith("/") ? [go].concat(may) : may.concat(go)))      // a path typed to its end is what Enter opens
        }
        return q !== "" && c === null ? out.concat(Links.web(raw)) : out
    }

    function fileRow(f, place) {
        return { kind: "file", name: Theme.g(f.dir ? 0xF024B : f.picture ? 0xF02E9 : 0xF0219) + "  " + f.name, path: f.path, place: place, file: f }
    }
    // inside a folder: its files and folders and nothing else; without words the newest files
    function insideFolder() {
        const top = FileFinder.full(folder) + "/"
        const out = FileFinder.found.filter(f => f.path.startsWith(top) && f.name.toLowerCase().indexOf(words) >= 0)
            .map(f => fileRow(f, f.path.slice(top.length, -f.name.length - 1)))
        if (FileFinder.answered !== forFiles) return out
        if (words !== "" && FileFinder.more > 0 && FileFinder.index)
            out.push({ kind: "more", name: Theme.g(0xF01D8) + "  " + FileFinder.more + " more in INDEX", q: words, folder: folder })
        if (!out.length && FileFinder.done) out.push({ kind: "everywhere", name: Theme.g(0xF02DC) + "  look in the whole home folder" })
        return out
    }

    // the menu is set up once it is mapped (a field cannot take the keyboard before)
    onOpenedChanged: if (opened) Qt.callLater(root.whenOpened)
    function whenOpened() {
        if (!opened) return
            folder = ""
            input.text = Ui.launcherPrefix
            query = input.text
            current = 0
            picked = false
            showJob = Ui.launcherJobs
            Ui.launcherJobs = false
            if (Voice.waiting !== "") Qt.callLater(() => { const w = Voice.waiting; Voice.waiting = ""; root.spoken(w) })
            allPrograms = false
            appsView = false
            selectedCategory = ""
            classicCurrent = 0
            // Application Dashboard starts where a fullscreen launcher is
            // expected to start: the complete application grid.  Kickoff
            // keeps its more useful compact favourites home.
            plasmaCategory = root.fullscreenMode || (root.attacheMenu && !root.pinnedApps.length) ? "ALL APPLICATIONS" : "FAVORITES"
            plasmaCurrent = 0
            classicSearch.text = input.text        // not what was typed the last time
            if (root.classicHome) classicSearch.forceActiveFocus()
            else input.forceActiveFocus()
            if (root.lgMode && lgLoader.item) lgLoader.item.resetMenu()
            cascadeTyped = false
            if (Config.launcherStyle === "cascade" && cascadeLoader.item) cascadeLoader.item.reset()
            header.replay()
            Windows.fetchTitles(Windows.windows.map(w => w.id))
            if (clipMode) Clipboard.refresh()
    }
    property var held: ({ q: "", at: 0, list: [] })
    onResultsChanged: current = Keep.place(held, query, results, current, Date.now())
    property var heldClassic: ({ q: "", at: 0, list: [] })
    onClassicItemsChanged: {
        const to = query.trim() === "" ? 0 : Keep.place(heldClassic, query, classicItems, classicCurrent, Date.now())
        classicCurrent = to
        Qt.callLater(() => { root.classicCurrent = to })
    }
    onPlasmaAppsChanged: Qt.callLater(() => { root.plasmaCurrent = 0 })

    function acceptClassic(i) {
        if (query.trim() !== "") { accept(i); return }
        const item = classicItems[i]
        if (!item) return
        if (item.kind === "app") {
            launchApp(item.entry)
        } else if (item.kind === "category") {
            selectedCategory = item.name
        }
    }

    function acceptPlasma(i) {
        const entry = plasmaApps[i]
        if (!entry) return
        launchApp(entry)
    }

    function launchApp(app) {
        if (!app || !app.id) return
        // Resolve only at activation; delegates keep plain data, never live QObjects.
        const entry = DesktopEntries.byId(app.id)
        if (!entry) { console.warn("Application no longer available: " + app.id); return }
        try {
            AppStart.run(entry)
            Usage.bump("app:" + app.name)
            Ui.launcher = false
        } catch (error) { console.warn("Could not launch " + app.id + ": " + error) }
    }

    // run a shell command: background job, or the admin TTY when it needs a terminal
    // raw = typed by you (your shell's syntax, runs in $SHELL); otherwise a built-in POSIX command
    function runCommand(cmd, label, forceTty, raw) {
        if (forceTty || Jobs.interactive(cmd)) {
            Ui.launcher = false
            if (!Sysadmin.type(cmd, raw)) Quickshell.execDetached([Config.terminal, "-e", raw ? Jobs.userShell : "sh", "-c", cmd])
            return
        }
        const job = Jobs.run(cmd, label, raw)
        if (job) {
            autoJobId = job.id
            showJob = true
        }
    }

    // a right click (or Shift+F10, the Menu key) on a file, a link or a clipboard entry: what can be done with it, the same
    // entries as anywhere (services/Things.qml)
    function thingMenu(r, at) {
        if (!r) return
        // an application: pin, desktop shortcut, its icon (the same menu in every launcher and on the desktop)
        if (r.kind === "app" && r.entry) { Menus.open(Icons.appMenu(r.entry, () => { Ui.launcher = false }), at.x, at.y, root.screen); return }
        const options = { after: () => { Ui.launcher = false } }
        if (r.kind === "clip" && !r.image) Clipboard.textOf(r.id, text => { if (Ui.launcher) Things.open(text, at.x, at.y, root.screen, options) })
        else if (r.kind === "file") Things.open(r.path, at.x, at.y, root.screen, options)
        else if (r.kind === "path") Things.open(String(r.path).replace(/^~(?=\/|$)/, Quickshell.env("HOME") || "~"), at.x, at.y, root.screen, options)
        else if (r.kind === "trawl" && Links.isLink(r.page.url)) Things.open(r.page.url, at.x, at.y, root.screen, options)
        else if ((r.kind === "web" || r.kind === "siphon") && Links.isLink(r.q)) Things.open(r.q, at.x, at.y, root.screen, options)
    }
    function accept(i) {
        const r = results[i]
        if (!r) return
        if (r.kind === "palette") {
            const p = r.entry
            // destructive commands run only when their full name was typed
            if (p.exact && query.replace(/^>+\s*/, "").trim().split(/\s/)[0].toLowerCase() !== p.name) {
                input.text = ">" + p.name
                return
            }
            if (p.arg && r.arg === "" && !p.optional) {
                // needs an argument: complete the name and wait for it
                input.text = ">" + p.name + " "
                return
            }
            Usage.bump("cmd:" + p.name)
            if (p.jobs) { autoJobId = 0; showJob = true; return }
            if (p.js) { Ui.launcher = false; p.js(r.arg); return }
            runCommand(p.cmd(r.arg), p.name + (r.arg ? " " + r.arg : ""), !!p.tty, p.name === "tty")
            return
        }
        if (r.kind === "everywhere") { leaveFolder(); return }
        if (r.kind === "cmd") { if (r.cmd.trim() !== "") runCommand(r.cmd, "", false, true); return }
        Ui.launcher = false
        if (r.kind === "app") { root.launchApp(r.entry) }
        else if (r.kind === "window") Windows.activate(r.id)
        else if (r.kind === "calc") Quickshell.execDetached(["wl-copy", "--", r.value])
        else if (r.kind === "path") Icons.openFolder(r.path.replace(/^~/, Quickshell.env("HOME") || "~"))
        else if (r.kind === "file") FileFinder.open(r.file)
        else if (r.kind === "more") FileFinder.showAll(r.q, r.folder)
        else if (r.kind === "siphon") Downloads.add(r.q, "auto")      // at once; its row in the bar and its notice say the rest
        else if (r.kind === "web") Panels.run("web", [r.words ? "--search" : "--open", r.q])
        else if (r.kind === "trawl") Trawl.go(r.page.url)
        else if (r.kind === "clip") Clipboard.copy(r.id)
        else if (r.kind === "locket") Locket.copy(r.item)
        else if (r.kind === "nox") Nox.ask(r.q)
        else if (r.kind === "clipclear") Clipboard.clear()
        else if (r.act === "admin") Ui.toggleAdmin()
        else if (r.act === "sidebar") Ui.sidebar = true
        else if (r.act === "reload") ShellLock.reload(true)
        else if (r.act === "panel") Panels.bring(r.panel)
        else if (r.act === "task") Journal.openDay(r.day)
    }

    // "todo …": a task for today, or for tomorrow when it starts with that word; said back as a notification
    function addTask(words) {
        let text = String(words || "").trim(), day = new Date()
        if (text === "") { Journal.openDay(Journal.today); return }
        const m = text.match(/^(tomorrow|jutro)\s+(.*)$/i)
        if (m) { day.setDate(day.getDate() + 1); text = m[2] }
        const id = Duties.addTask(text, Journal.dateKey(day))
        if (id !== "") Quickshell.execDetached(["notify-send", "-a", "STRATA", "-i", "appointment-new", "TASK // " + Duties.parse(text).text, (m ? "tomorrow" : "today") + (Duties.parse(text).at ? " · " + Duties.parse(text).at : "")])
    }

    // the open windows of an application
    function appWindows(entry) {
        if (!entry || !entry.id) return []
        const bare = String(entry.id).replace(/\.desktop$/, "").toLowerCase()
        const tail = bare.split(".").pop()
        return (Windows.windows || []).filter(w => {
            const c = String(w.cls || "").toLowerCase()
            return c === bare || c === tail || c.split(".").pop() === tail
        })
    }

    // a right click on an application, in every style: pin, desktop shortcut, its icon (Icons.appMenu, ROADMAP 70)
    function appMenuAt(entry, area, ev) {
        const e = entry && entry.id ? (DesktopEntries.byId(entry.id) || entry) : entry
        if (!e) return
        const at = area.mapToItem(null, ev.x, ev.y)
        Menus.open(Icons.appMenu(e, () => { Ui.launcher = false }), at.x, at.y, root.screen)
    }

    readonly property var lgFace: lgMode ? lgLoader.item : null
    function selected() {
        if (!lgMode || !lgLoader.item) return results[classicHome ? classicCurrent : current]
        const row = lgLoader.item.combinedSearchResults[lgLoader.item.searchIndex]
        return row ? row.raw : undefined
    }
    readonly property bool mayLookInside: { const r = results[current]; return !!r && (r.kind === "file" && r.file.dir || r.kind === "path" && FileFinder.exact !== "") }
    function complete() {
        const r = selected()
        if (r && r.kind === "file" && r.file.dir) enterFolder(r.file.place + "/" + r.file.name, "")
        else if (r && r.kind === "path" && FileFinder.exact !== "" && FileFinder.answered === forFiles) enterFolder(FileFinder.exact, "")
        if (r && r.kind === "palette") input.text = ">" + r.name + (r.entry.arg ? " " : "")
    }

    Rectangle {
        anchors.fill: parent
        opacity: rev.progress
        color: root.cornerMode ? "transparent" : Theme.scrim
        MouseArea { anchors.fill: parent; onClicked: Ui.launcher = false }
    }

    GlassUnder {                                   // Wayfire: the blur under the glass start menu only
        id: startUnder
        screen: root.screen
        wanted: root.glassStart && root.opened && root.cornerMode && !carry.out
        area: Qt.rect(card.x, card.y, card.width, card.height)
    }

    Loader {                                       // the plain start menu, at the corner the launcher opens from
        id: cascadeLoader
        active: Config.launcherStyle === "cascade"
        visible: root.cascadeMode
        opacity: rev.progress
        x: Config.launcherCorner === "right" ? parent.width - width - root.cornerInset - root.rightRoom : root.cornerInset + root.leftRoom
        y: root.cornerAtBottom ? parent.height - root.safeBottom - height : root.safeTop
        sourceComponent: CascadeMenu { launcher: root }
    }

    Repeater {                                     // "descent": the outlines of the levels gone into, a click goes back to one
        model: root.levels
        Box {
            required property int index
            readonly property int behind: root.levels - index
            visible: card.visible
            opacity: rev.progress * Math.min(0.75, 0.3 + 0.15 * index)
            scale: rev.scale
            transform: Translate { x: rev.dx; y: rev.dy }
            ceremonial: true
            x: card.x - behind * root.levelStep
            y: card.y - behind * root.levelStep
            width: card.width
            height: card.height
            color: Theme.bg
            MouseArea { anchors.fill: parent; onClicked: { for (let n = parent.behind; n > 0; n--) lgLoader.item.popNode(); input.forceActiveFocus() } }
        }
    }

    Box {
        id: card
        visible: !root.cascadeMode
        opacity: rev.progress
        scale: rev.scale
        transform: Translate { x: rev.dx; y: rev.dy }
        ceremonial: true
        x: root.fullscreenMode ? 0 : root.cornerMode
            ? (Config.launcherCorner === "right" ? parent.width - width - root.cornerInset - root.rightRoom : root.cornerInset + root.leftRoom)
            : Math.round((parent.width - width) / 2) + root.levels * root.levelStep
        y: root.fullscreenMode ? root.safeTop : root.descentMode ? Math.round(root.descentTop) + root.levels * root.levelStep : root.cornerMode
            ? (root.cornerAtBottom
                ? parent.height - root.safeBottom - height
                : root.safeTop)
            : root.safeTop + Math.max(0, (root.safeHeight - height) / 2)
        width: root.fullscreenMode ? parent.width : root.cornerMode
            ? Math.min(root.attacheMenu ? 460 : root.classicMode && Config.surfaceStyle === "glass" ? 472 : root.classicMode ? 520 : 540, parent.width - 12)
            : Math.min(root.descentMode ? Theme.px(400) : root.paletteMode || root.showJob ? Config.launcherWideWidth : Config.launcherWidth, parent.width - 60)
        height: root.fullscreenMode ? root.safeHeight : root.cornerMode
            ? Math.min(root.attacheMenu ? 480 : root.classicHome ? root.classicNeed : root.classicMode ? 470 : Config.launcherHeight,      // the two-pane menu: no taller than its two panes need
                root.safeHeight)
            : Math.min(root.descentMode && lgLoader.item ? Math.ceil(root.descentRest + lgLoader.item.listNeed) : root.paletteMode || root.showJob ? Config.launcherWideHeight : Config.launcherHeight, root.safeHeight)
        brackets: !root.cornerMode && !root.fullscreenMode
        bare: root.glassStart
        shadowEnabled: !root.glassStart
        color: root.glassStart ? "transparent" : Config.surfaceStyle === "flat" || Config.surfaceStyle === "slab" || Config.surfaceStyle === "bevel" ? Theme.surface : Theme.glassOverlay
        Behavior on width { NumberAnimation { duration: Config.motionDuration; easing.type: Config.motionEasing } }
        Behavior on height { NumberAnimation { duration: Config.motionDuration; easing.type: Config.motionEasing } }

        MouseArea { anchors.fill: parent } // swallow clicks so they do not close the launcher

        GlassSurface {
            id: startGlass
            anchors.fill: parent
            visible: root.glassStart
            radius: 8
            tintAlpha: startUnder.active ? 0 : Config.glassTintAlpha
        }

        Loader {                                       // GHOST's scanner: a part of the window, from its top to its bottom
            id: identSlot
            active: Config.launcherScan && Config.launcherStyle === "palette"
            visible: root.scanMode
            width: Math.round(262 * Config.uiScaleFactor)
            x: parent.width - width
            height: parent.height
            sourceComponent: IdentCard { launcher: root }
        }

        ColumnLayout {
            id: cardColumn
            anchors.fill: parent
            anchors.margins: root.glassStart ? 7 : Theme.pad + 4
            anchors.topMargin: root.glassStart ? 7 : Theme.pad + 4
            anchors.rightMargin: root.scanMode ? identSlot.width + Theme.pad + 4 : root.glassStart ? 7 : Theme.pad + 4
            spacing: Theme.gap

            RowLayout {
                Layout.fillWidth: true
                visible: !root.classicHome && (!root.lgMode || root.descentMode) && !(root.attacheMenu && root.plasmaHome)       // the Wonderland menu has no title line: the field, then the list
                TypeText {
                    id: header
                    // the name keeps its room; the line of hints beside it is what gives way (it cut the name to "RUN // 200 r…")
                    Layout.maximumWidth: cardColumn.width * (root.descentMode ? 1 : 0.7)     // the column's width, set from outside: the row's own, read in its own pass, made it rearrange again
                    elide: Text.ElideRight
                    content: Theme.head(root.clipMode
                        ? "CLIPBOARD // " + (Clipboard.backend === "none" ? "no backend (install cliphist or run copyq)" : Clipboard.backend + " · " + root.results.length)
                        : root.noxMode ? "NOX // Enter hands it over; it answers in its window"
                        : root.locketMode ? "LOCKET // " + (!Locket.service ? "no keyring answered" : root.results.length + "  ·  Enter copies the password, Shift+Enter the login")
                        : root.showJob && root.autoJobId === 0 ? "JOBS // " + (Jobs.runningAll > 0 ? Jobs.runningAll + " running" : "nothing runs")
                        : root.showJob && Jobs.current ? "JOB #" + Jobs.current.id + " // " + (Jobs.current.running ? "running" : "exit " + Jobs.current.code)
                        : root.folder !== "" ? "RUN // " + (root.results.some(r => r.kind === "everywhere") ? "nothing here" : root.words === "" ? "newest files" : root.results.length + (root.results.length === 1 ? " result" : " results"))
                        : root.descentMode && root.query.trim() === "" ? [Theme.say("RUN")].concat(lgLoader.item ? lgLoader.item.trail.map(t => Theme.plain ? t : t.toUpperCase()) : []).join(" › ")
                        : root.paletteMode ? "COMMAND // " + root.results.length + (Jobs.runningCount > 0 ? "  ·  " + Jobs.runningCount + " running" : "")
                        : root.classicMode ? (root.allPrograms ? (root.selectedCategory || "All Programs") : "Start")
                        : root.fullscreenMode ? "APPLICATION DASHBOARD // " + root.plasmaCategory
                        : root.lgMode && !root.descentMode ? "THROUGH THE LOOKING-GLASS // " + (root.query.trim() === "" ? root.apps.length + " curios" : root.results.length + " reflections")
                        : root.ccMode ? "DECK // " + (root.query.trim() === "" ? root.apps.length + " apps" : root.results.length + " matches")
                        : root.plasmaMode ? (Theme.tonal ? Theme.say(root.plasmaCategory) : "APPLICATIONS // " + root.plasmaCategory)
                        : root.query.trim() === "" ? "RUN" : "RUN // " + root.found + (root.found === 1 ? " result" : " results"))
                    font.family: Theme.fontDisplay
                    font.pixelSize: Theme.fontLarge
                }
                Txt {
                    visible: !root.descentMode
                    text: root.fullscreenMode ? Theme.say("FULLSCREEN · CATEGORIES · ESC CLOSE")
                        : root.cornerMode ? (root.classicMode ? "Programs and places" : Theme.tonal ? "type to search · > commands · ; clipboard" : Theme.say("APPLICATIONS"))
                        : root.scanMode ? "> command   ; clipboard   : panels"
                        : "apps · windows · commands · math   ·   > command   ; clipboard   : panels   * passwords"
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignRight
                    elide: Text.ElideRight
                    color: Theme.fgFaint
                    font.pixelSize: Theme.fontSmall
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: root.descentMode ? 38 : Theme.tonal || root.lgMode ? 44 : 38
                visible: !root.classicHome
                color: Theme.tonal ? Theme.alpha(Theme.fg, 0.07) : Theme.bgAlt
                radius: Theme.tonal ? Theme.soft(height / 2) : root.lgMode && !root.descentMode ? Math.min(Theme.radius, 10) : Theme.hl
                border.width: Theme.tonal ? (input.activeFocus ? 1 : 0) : 1
                border.color: Theme.tonal ? Theme.alpha(Theme.accent, 0.6) : root.lgMode && !root.descentMode ? Qt.alpha(Theme.amber, 0.55) : Theme.line

                Row {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.tonal ? 16 : 10
                    spacing: Theme.tonal ? 10 : 8
                    Txt { id: searchPrompt; text: Theme.plain ? Theme.gSearch : ">"; font.bold: !Theme.plain; color: Theme.tonal ? Theme.fgDim : Theme.fg
                          font.pixelSize: Theme.tonal ? Theme.fontLarge + 2 : Theme.fontLarge; height: parent.height; verticalAlignment: Text.AlignVCenter }
                    FolderLabel { id: folderLabel; launcher: root; height: parent.height; most: parent.width * 0.5; fontSize: Theme.fontNormal }
                    TextInput {
                        id: input
                        width: Math.max(0, parent.width - searchPrompt.width - parent.spacing - 12 - (micButton.visible ? micButton.width + 12 : 0) - (folderLabel.visible ? folderLabel.width + parent.spacing : 0))
                        height: parent.height
                        clip: true
                        autoScroll: true
                        verticalAlignment: TextInput.AlignVCenter
                        color: Theme.fg
                        selectionColor: Theme.fg
                        selectedTextColor: Theme.bg
                        font.family: Theme.font
                        font.pixelSize: Theme.fontLarge
                        cursorDelegate: Rectangle {
                            width: Theme.tonal ? 2 : 9
                            color: Theme.tonal ? Theme.accent : Theme.fg
                            SequentialAnimation on opacity {
                                loops: Animation.Infinite
                                NumberAnimation { to: 0; duration: 500 }
                                NumberAnimation { to: 1; duration: 500 }
                            }
                        }
                        onTextChanged: root.ask()
                        onTextEdited: root.showJob = false
                        Txt {                                   // tonal: say what the field is for
                            anchors.verticalCenter: parent.verticalCenter
                            visible: Theme.tonal && input.text === "" && root.folder === ""
                            text: "Search apps, windows and commands"
                            color: Theme.fgFaint
                            font.pixelSize: Theme.fontNormal
                        }
                        Keys.onReleased: ev => root.carry.keyUp(ev)
                        Keys.onPressed: ev => {
                            const ctrl = ev.modifiers & Qt.ControlModifier
                            if (Voice.on && root.speaking(ev)) return
                            if (ev.key === Qt.Key_Escape) {
                                if (root.showJob) root.showJob = false
                                else if (root.lgMode && lgLoader.item && lgLoader.item.handleEscape()) {}
                                else if (root.classicHome && root.selectedCategory !== "") root.selectedCategory = ""
                                else if (root.classicHome && root.allPrograms) root.allPrograms = false
                                else Ui.launcher = false
                                ev.accepted = true
                            }
                            else if (ev.key === Qt.Key_Backspace && input.text === "" && root.folder !== "") { root.leaveFolder(); ev.accepted = true }
                            else if (root.nbHome && nbLoader.item && !ctrl && nbLoader.item.handle(ev.key)) { ev.accepted = true }      // the column browser takes the arrows and Enter
                            else if (root.lgMode && lgLoader.item && !ctrl && !(ev.modifiers & Qt.ShiftModifier && root.locketMode) && lgLoader.item.handle(ev.key)) { ev.accepted = true }
                            else if (root.ccMode && ccLoader.item && !ctrl && !(ev.modifiers & Qt.ShiftModifier && root.locketMode) && ccLoader.item.handle(ev.key)) { ev.accepted = true }
                            else if (ev.key === Qt.Key_C && ctrl && root.showJob && Jobs.current && Jobs.current.running && input.selectedText === "") { Jobs.kill(Jobs.current); ev.accepted = true }
                            else if (ev.key === Qt.Key_Menu || ev.key === Qt.Key_F10 && (ev.modifiers & Qt.ShiftModifier)) {     // the right click's menu
                                const row = list.visible ? list.itemAtIndex(root.current) : null
                                root.thingMenu(root.selected(), row ? row.mapToItem(null, 24, row.height) : input.mapToItem(null, 0, input.height))
                                ev.accepted = true
                            }
                            else if (ev.key === Qt.Key_Space && ctrl) {            // the quick look of the selected file (Space alone types)
                                const r = root.selected()
                                if (r && (r.kind === "path" || r.kind === "file")) QuickLook.open(String(r.path))
                                ev.accepted = true
                            }
                            else if (ev.key === Qt.Key_Tab) { root.complete(); ev.accepted = true }
                            else if (ev.key === Qt.Key_Down) {
                                if (root.classicHome) root.classicCurrent = Math.min(root.classicItems.length - 1, root.classicCurrent + 1)
                                else if (root.plasmaHome) root.plasmaCurrent = Math.min(root.plasmaApps.length - 1, root.plasmaCurrent + (root.nextMode ? 1 : plasmaGrid.gridColumns))
                                else root.current = Math.min(root.results.length - 1, root.current + 1)
                                ev.accepted = true
                            }
                            else if (ev.key === Qt.Key_Up) {
                                if (root.classicHome) root.classicCurrent = Math.max(0, root.classicCurrent - 1)
                                else if (root.plasmaHome) root.plasmaCurrent = Math.max(0, root.plasmaCurrent - (root.nextMode ? 1 : plasmaGrid.gridColumns))
                                else root.current = Math.max(0, root.current - 1)
                                ev.accepted = true
                            }
                            else if (root.attacheMenu && root.plasmaHome && (ev.key === Qt.Key_Right || ev.key === Qt.Key_Left)) {
                                const groups = root.plasmaCategories
                                const i = groups.findIndex(g => g.label === root.plasmaCategory)
                                root.plasmaCategory = groups[(i + (ev.key === Qt.Key_Right ? 1 : -1) + groups.length) % groups.length].label
                                root.plasmaCurrent = 0
                                ev.accepted = true
                            }
                            else if (root.plasmaHome && ev.key === Qt.Key_Right) {
                                root.plasmaCurrent = Math.min(root.plasmaApps.length - 1, root.plasmaCurrent + 1); ev.accepted = true
                            }
                            else if (root.plasmaHome && ev.key === Qt.Key_Left) {
                                root.plasmaCurrent = Math.max(0, root.plasmaCurrent - 1); ev.accepted = true
                            }
                            else if ((ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) && (ev.modifiers & Qt.ShiftModifier) && root.locketMode) {
                                const r = root.selected()
                                if (r && r.kind === "locket") { Ui.launcher = false; Locket.copyUser(r.item) }
                                ev.accepted = true
                            }
                            else if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) {
                                if (root.classicHome) root.acceptClassic(root.classicCurrent)
                                else if (root.plasmaHome) root.acceptPlasma(root.plasmaCurrent)
                                else root.accept(root.current)
                                ev.accepted = true
                            }
                            else if (ev.key === Qt.Key_Delete && (ev.modifiers & Qt.ShiftModifier) && root.clipMode) {
                                const r = root.selected()
                                if (r && r.kind === "clip") Clipboard.remove(r.id)
                                ev.accepted = true
                            }
                        }
                    }
                    MicButton { id: micButton; height: parent.height; font.pixelSize: Theme.fontLarge }
                }
            }

            // ---------------------------------------------------- KDE Plasma launchers
            // Kickoff-like popup and fullscreen Application Dashboard share
            // the same category/app model; geometry and tile scale distinguish them.
            Loader {
                id: lgLoader
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: root.lgMode
                visible: root.lgMode
                sourceComponent: LookingGlassLauncher { launcher: root; trace: root.descentMode }
            }
            Loader {
                id: ccLoader
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: root.ccMode
                visible: root.ccMode
                sourceComponent: CommandCenter { launcher: root; atelier: Config.launcherDeckTiles }
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.plasmaHome && !root.nextMode
                spacing: root.attacheMenu ? 3 : root.fullscreenMode ? 24 : Theme.gap

                Rectangle {
                    Layout.preferredWidth: root.attacheMenu ? 142 : root.fullscreenMode ? 210 : Theme.tonal ? 168 : 148
                    Layout.fillHeight: true
                    color: Theme.tonal ? Theme.alpha(Theme.fg, 0.04) : Theme.bgAlt
                    radius: Theme.tonal ? Theme.soft(16) : root.fullscreenMode ? Theme.radius : Math.min(6, Theme.radius)      // a square look stays square
                    border.width: Theme.tonal ? 0 : 1
                    border.color: Theme.lineDim

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 8
                        spacing: 3
                        RowLayout {                     // tonal: you, at the head of the menu
                            visible: !root.attacheMenu && Theme.tonal && !root.fullscreenMode
                            Layout.fillWidth: true
                            Layout.bottomMargin: 4
                            spacing: 8
                            AvatarDisc { size: 36; Layout.preferredWidth: size; Layout.preferredHeight: size; interactive: true; onClicked: { Ui.launcher = false; Avatar.pick() } }
                            Txt { Layout.fillWidth: true; text: Avatar.name; font.weight: Font.DemiBold; elide: Text.ElideRight }
                        }
                        Txt {
                            visible: !root.attacheMenu && (!Theme.tonal || root.fullscreenMode)
                            Layout.fillWidth: true
                            text: root.fullscreenMode ? "CATEGORIES" : (Quickshell.env("USER") || "APPLICATIONS")
                            color: Theme.fgDim
                            font.bold: true
                            font.pixelSize: Theme.fontSmall
                            elide: Text.ElideRight
                        }
                        ListView {
                            id: plasmaCategoryList
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.minimumHeight: 0
                            clip: true
                            spacing: 3
                            boundsBehavior: Flickable.StopAtBounds
                            model: root.plasmaCategories
                            delegate: Rectangle {
                                id: plasmaCat
                                required property var modelData
                                width: ListView.view.width
                                height: root.fullscreenMode ? 34 : Theme.tonal ? 32 : 29
                                radius: Theme.tonal ? Theme.soft(height / 2) : Math.min(5, Theme.radius)
                                readonly property bool chosen: root.plasmaCategory === modelData.label
                                color: root.attacheMenu ? (chosen || plasmaCatMouse.containsMouse ? Theme.bgRaised : "transparent") : Theme.tonal ? (chosen ? Theme.accentSoft : plasmaCatMouse.containsMouse ? Theme.hoverLayer : "transparent")
                                    : chosen ? Theme.accent
                                    : (plasmaCatMouse.containsMouse ? Theme.bgRaised : "transparent")
                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 8
                                    anchors.rightMargin: 8
                                    Txt {
                                        visible: Theme.tonal
                                        text: root.categoryGlyph(plasmaCat.modelData.label)
                                        color: plasmaCat.chosen ? Theme.accentInk : Theme.fgDim
                                        font.pixelSize: 15
                                    }
                                    Txt {
                                        Layout.fillWidth: true
                                        text: Theme.say(plasmaCat.modelData.label)
                                        color: root.attacheMenu ? Theme.fg : Theme.tonal ? (plasmaCat.chosen ? Theme.accentInk : Theme.fg) : plasmaCat.chosen ? Theme.onAccent : Theme.fg
                                        font.pixelSize: Theme.fontSmall
                                        font.weight: plasmaCat.chosen ? (Theme.tonal ? Font.DemiBold : Font.Bold) : Font.Normal
                                        elide: Text.ElideRight
                                    }
                                    Txt {
                                        text: plasmaCat.modelData.count
                                        color: Theme.tonal ? (plasmaCat.chosen ? Theme.accentInk : Theme.fgFaint) : plasmaCat.chosen ? Theme.onAccent : Theme.fgFaint
                                        font.pixelSize: Theme.tonal ? 10 : 9
                                    }
                                }
                                MouseArea {
                                    id: plasmaCatMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: root.plasmaCategory = plasmaCat.modelData.label
                                }
                            }
                        }
                        // tonal: the four as one row of round icon buttons (settings, lock, log out, shut down)
                        RowLayout {
                            visible: Theme.tonal && !root.fullscreenMode
                            Layout.fillWidth: true
                            spacing: 4
                            Btn { Layout.fillWidth: true; flat: true; label: Theme.g(0xF0493); fontSize: 16; Accessible.name: "Settings"; onClicked: { Ui.launcher = false; Panels.setOpen("cfg", true) } }
                            Btn { Layout.fillWidth: true; flat: true; label: Theme.gLock; fontSize: 16; Accessible.name: "Lock"; onClicked: { Ui.launcher = false; Compositor.lock() } }
                            Btn { Layout.fillWidth: true; flat: true; label: Theme.gLogout; fontSize: 16; confirm: true; confirmLabel: "?"; Accessible.name: "Log out"; onClicked: { Ui.launcher = false; Compositor.logout() } }
                            Btn { Layout.fillWidth: true; flat: true; label: Theme.gPower; fontSize: 16; confirm: true; confirmLabel: "?"; danger: true; Accessible.name: "Shut down"; onClicked: { Ui.launcher = false; Quickshell.execDetached(["systemctl", "poweroff"]) } }
                        }
                        Btn { visible: !Theme.tonal || root.fullscreenMode; Layout.fillWidth: true; label: "SETTINGS"; onClicked: { Ui.launcher = false; Panels.setOpen("cfg", true) } }
                        Btn { visible: !Theme.tonal || root.fullscreenMode; Layout.fillWidth: true; label: "LOCK"; onClicked: { Ui.launcher = false; Compositor.lock() } }
                        // the application menu ends with the session, as on a workstation desktop: both ask before acting.
                        // Not on the full-screen dashboard (BLACKOUT): two buttons keep it clean; CONTROL has log out and shut down.
                        Btn { visible: !root.fullscreenMode && !Theme.tonal; Layout.fillWidth: true; label: "LOG OUT"; confirm: true; onClicked: { Ui.launcher = false; Compositor.logout() } }
                        Btn { visible: !root.fullscreenMode && !Theme.tonal; Layout.fillWidth: true; label: "SHUT DOWN"; confirm: true; danger: true; onClicked: { Ui.launcher = false; Quickshell.execDetached(["systemctl", "poweroff"]) } }
                    }
                }

                GridView {
                    id: plasmaGrid
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: root.plasmaApps
                    // 0 = automatic; launcherIconSize / launcherGridColumns override the preset's grid
                    readonly property bool spread: Config.arcana && Theme.tonal && !root.fullscreenMode && !root.attacheMenu && root.plasmaCategory === "FAVORITES"      // the favourites as cards
                    readonly property int iconSize: Config.launcherIconSize > 0 ? Config.launcherIconSize : (root.fullscreenMode ? 64 : 46)
                    readonly property int tileWidth: Math.max(root.fullscreenMode ? 132 : 94, iconSize + 36)
                    readonly property int gridColumns: root.attacheMenu ? 1 : Config.launcherGridColumns > 0 ? Config.launcherGridColumns : Math.max(1, Math.floor(width / tileWidth))
                    cellWidth: root.attacheMenu ? Math.max(1, width) : Math.max(tileWidth, Math.floor(width / gridColumns))
                    cellHeight: root.attacheMenu ? Math.max(30, Theme.fontSmall + 14) : spread ? iconSize + 100 : Math.max(root.fullscreenMode ? 126 : 94, iconSize + 62)
                    currentIndex: root.plasmaCurrent
                    highlightMoveDuration: Config.motionDuration
                    onCurrentIndexChanged: positionViewAtIndex(currentIndex, GridView.Contain)

                    delegate: Rectangle {
                        id: plasmaTile
                        required property var modelData
                        required property int index
                        width: plasmaGrid.cellWidth - (root.attacheMenu ? 0 : 8)
                        height: plasmaGrid.cellHeight - (root.attacheMenu ? 1 : plasmaGrid.spread ? 14 : 8)
                        transform: Translate {              // the chosen card is drawn a little out of the spread
                            y: plasmaGrid.spread && plasmaTile.index !== root.plasmaCurrent ? 6 : 0
                            Behavior on y { enabled: !Config.reducedMotion; NumberAnimation { duration: 120; easing.type: Easing.OutCubic } }
                        }
                        Loader {
                            active: plasmaGrid.spread
                            anchors.fill: parent
                            sourceComponent: Item {
                                ArcanaFrame { inset: 4; notch: 7; line: Theme.alpha(Theme.amber, plasmaTile.index === root.plasmaCurrent ? 0.55 : 0.22) }
                                Text {
                                    y: 10
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    textFormat: Text.PlainText
                                    text: Arcana.roman(plasmaTile.index + 1)
                                    color: plasmaTile.index === root.plasmaCurrent ? Theme.amber : Theme.fgFaint
                                    font.family: Theme.fontDisplay
                                    font.pixelSize: 11
                                }
                            }
                        }
                        radius: root.attacheMenu ? 0 : plasmaGrid.spread ? 5 : Theme.tonal ? Theme.soft(16) : Theme.radius
                        color: root.attacheMenu ? (index === root.plasmaCurrent ? Theme.accent : "transparent")
                            : Theme.tonal ? (index === root.plasmaCurrent ? Theme.accentSofter : plasmaTileMouse.containsMouse ? Theme.hoverLayer : plasmaGrid.spread ? Theme.alpha(Theme.fg, 0.03) : "transparent")
                            : index === root.plasmaCurrent ? Theme.accent
                            : (plasmaTileMouse.containsMouse ? Theme.bgRaised : "transparent")
                        border.width: Theme.tonal ? (index === root.plasmaCurrent || plasmaGrid.spread ? 1 : 0) : plasmaTileMouse.containsMouse && index !== root.plasmaCurrent ? 1 : 0
                        Behavior on color { enabled: Theme.tonal; ColorAnimation { duration: 110 } }
                        border.color: plasmaGrid.spread ? (index === root.plasmaCurrent ? Theme.accent : Theme.line) : Theme.tonal ? Theme.alpha(Theme.accent, 0.35) : Theme.lineDim

                        RowLayout {
                            visible: root.attacheMenu
                            anchors.fill: parent
                            anchors.leftMargin: 6
                            anchors.rightMargin: 6
                            spacing: 8
                            AppIcon {
                                Layout.preferredWidth: 18
                                Layout.preferredHeight: 18
                                source: root.attacheMenu ? root.iconPathFor(plasmaTile.modelData.icon) : ""
                                fallbackText: plasmaTile.modelData.name
                                ink: compactName.color
                            }
                            Txt {
                                id: compactName
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                text: plasmaTile.modelData.name
                                color: plasmaTile.index === root.plasmaCurrent ? Theme.onAccent : Theme.fg
                                font.pixelSize: Theme.fontSmall
                                elide: Text.ElideRight
                            }
                        }
                        Column {
                            visible: !root.attacheMenu
                            anchors.centerIn: parent
                            anchors.verticalCenterOffset: plasmaGrid.spread ? 7 : 0
                            width: parent.width - (plasmaGrid.spread ? 18 : 12)
                            spacing: plasmaGrid.spread ? 14 : 5
                            AppIcon {
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: plasmaGrid.iconSize
                                height: width
                                source: root.attacheMenu ? "" : root.iconPathFor(plasmaTile.modelData.icon)
                                fallbackText: plasmaTile.modelData.name
                                ink: plasmaTile.index === root.plasmaCurrent && !Theme.tonal ? Theme.onAccent : Theme.fg
                            }
                            Txt {
                                width: parent.width
                                text: plasmaTile.modelData.name
                                horizontalAlignment: Text.AlignHCenter
                                color: plasmaTile.index === root.plasmaCurrent && !Theme.tonal ? Theme.onAccent : Theme.fg
                                font.family: plasmaGrid.spread ? Theme.fontDisplay : Theme.font
                                font.pixelSize: Theme.fontSmall + (plasmaGrid.spread ? 2 : 0)
                                font.weight: plasmaGrid.spread ? Font.Normal : plasmaTile.index === root.plasmaCurrent ? (Theme.tonal ? Font.DemiBold : Font.Bold) : Font.Normal
                                elide: Text.ElideRight
                            }
                        }
                        MouseArea {
                            id: plasmaTileMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onEntered: root.plasmaCurrent = plasmaTile.index
                            onClicked: ev => {
                                root.plasmaCurrent = plasmaTile.index
                                if (ev.button === Qt.RightButton) root.appMenuAt(root.plasmaApps[plasmaTile.index], plasmaTileMouse, ev)
                                else root.acceptPlasma(plasmaTile.index)
                            }
                        }
                    }
                }
            }

            // ---------------------------------------------------- Windows-style Start home
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.classicHome
                // Windows 7's Start menu is a tall, fairly narrow two-column
                // menu with only a slim gutter between the panes.
                spacing: 3

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 2

                    ListView {
                        id: classicList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        // opaque white body under the glass frame
                        Rectangle { z: -1; parent: classicList; anchors.fill: parent; visible: root.glassStart; color: root.glassDark ? Qt.alpha("#0b1826", 0.78) : "#ffffff"; radius: 3
                                    border.width: root.glassDark ? 1 : 0; border.color: Qt.alpha("white", 0.2) }
                        model: root.classicItems
                        currentIndex: root.classicCurrent
                        highlightMoveDuration: 0
                        onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)

                        delegate: Rectangle {
                            id: classicRow
                            required property var modelData
                            required property int index
                            readonly property bool selected: index === root.classicCurrent
                            width: ListView.view.width
                            height: root.glassStart ? Math.max(root.allPrograms ? 26 : 38, Theme.fontNormal + 10) : root.allPrograms ? 31 : 42
                            color: selected ? (root.glassDark ? Qt.alpha(Config.aeroGlowTint, 0.38) : root.glassStart ? "#cde8ff" : Theme.accent) : (classicMouse.containsMouse ? (root.glassDark ? Qt.alpha("white", 0.12) : root.glassStart ? "#eaf1fa" : Theme.bgRaised) : "transparent")
                            border.width: root.glassStart && selected ? 1 : 0
                            border.color: "#7da2ce"
                            radius: root.glassStart ? 3 : Theme.hl

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 8
                                spacing: root.allPrograms ? 6 : 9
                                AppIcon {
                                    Layout.preferredWidth: root.allPrograms ? 20 : (root.glassStart ? 32 : 28)
                                    Layout.preferredHeight: root.allPrograms ? 20 : (root.glassStart ? 32 : 28)
                                    visible: classicRow.modelData.kind === "app"
                                    source: visible ? root.iconPathFor(classicRow.modelData.entry.icon) : ""
                                    fallbackText: visible ? classicRow.modelData.name : ""
                                ink: root.glassStart ? root.paneInk : classicRow.selected ? Theme.onAccent : Theme.fg
                                }
                                Txt {
                                    visible: classicRow.modelData.kind !== "app"
                                    text: classicRow.modelData.kind === "back" ? "‹" : "▸"
                                    font.bold: true
                                    color: root.glassStart ? root.paneInk : classicRow.selected ? Theme.onAccent : Theme.fgDim
                                }
                                Txt {
                                    Layout.fillWidth: true
                                    text: classicRow.modelData.name + (classicRow.modelData.place ? "   · " + classicRow.modelData.place : "")
                                    color: root.glassStart ? root.paneInk : classicRow.selected ? Theme.onAccent : Theme.fg
                                    font.bold: classicRow.modelData.kind !== "app"
                                    elide: Text.ElideRight
                                }
                                Txt {
                                    visible: classicRow.modelData.kind === "category"
                                    text: visible ? (root.glassStart ? "›" : classicRow.modelData.count) : ""
                                    color: root.glassStart ? root.paneInk : classicRow.selected ? Theme.onAccent : Theme.fgFaint
                                    font.pixelSize: Theme.fontSmall
                                }
                            }
                            MouseArea {
                                id: classicMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                onEntered: {
                                    root.classicCurrent = classicRow.index
                                    // KDE's optional "switch tabs on hover" behaviour:
                                    // moving across categories updates the application pane.
                                    if (classicRow.modelData.kind === "category")
                                        root.selectedCategory = classicRow.modelData.name
                                }
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                preventStealing: classicRow.modelData.kind === "file"
                                onPressed: ev => root.carry.pressed(classicRow.modelData, ev)
                                onPositionChanged: ev => root.carry.moved(classicMouse, ev)
                                onClicked: ev => {
                                    if (ev.button === Qt.RightButton) { if (classicRow.modelData.kind === "app") root.appMenuAt(classicRow.modelData.entry, classicMouse, ev) }
                                    else root.acceptClassic(classicRow.index)
                                }
                            }
                        }
                    }

                    Btn {
                        Layout.fillWidth: true
                        label: root.glassStart ? (root.allPrograms ? "◂  Back" : "▸  All Programs") : root.allPrograms ? "‹  PINNED" : "ALL PROGRAMS  ›"
                        active: root.allPrograms
                        onClicked: {
                            root.allPrograms = !root.allPrograms
                            root.selectedCategory = root.allPrograms && root.categoryGroups.length > 0
                                ? root.categoryGroups[0].label : ""
                            classicSearch.forceActiveFocus()
                        }
                    }

                    // Windows 7 keeps search at the foot of the programs pane,
                    // directly above the taskbar rather than above the menu.
                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: Math.max(30, Theme.fontSmall + 12)
                        color: root.glassStart ? (root.glassDark ? "#132131" : "#ffffff") : Theme.bgAlt
                        border.width: 1
                        border.color: root.glassStart ? (classicSearch.activeFocus ? "#659dc8" : "#9ba9b4") : Theme.line

                        Row {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 6
                            spacing: 6
                            FolderLabel { id: classicLabel; launcher: root; height: parent.height; most: parent.width * 0.5; fontSize: Theme.fontSmall }
                            TextInput {
                                id: classicSearch
                                Text {
                                    anchors.left: parent.left
                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: !parent.text.length && root.folder === ""
                                    text: "Search programs and files"
                                    color: root.glassStart ? Qt.alpha(root.paneInk, 0.7) : Theme.fgDim
                                    font: parent.font
                                }
                                width: parent.width - searchGlyph.width - parent.spacing - (classicMic.visible ? classicMic.width + parent.spacing : 0) - (classicLabel.visible ? classicLabel.width + parent.spacing : 0)
                                height: parent.height
                                verticalAlignment: TextInput.AlignVCenter
                                color: root.glassStart ? root.paneInk : Theme.fg
                                selectionColor: Theme.fg
                                selectedTextColor: Theme.bg
                                font.family: Theme.font
                                font.pixelSize: Theme.fontSmall
                                clip: true
                                onTextEdited: {
                                    input.text = text
                                    input.cursorPosition = input.text.length
                                    if (!root.classicHome) Qt.callLater(() => input.forceActiveFocus())
                                }
                                Keys.onReleased: ev => root.carry.keyUp(ev)
                                Keys.onPressed: ev => {
                                    if (Voice.on && root.speaking(ev)) return
                                    if (ev.key === Qt.Key_Escape) {
                                        if (root.classicHome && root.selectedCategory !== "") root.selectedCategory = ""
                                        else if (root.classicHome && root.allPrograms) root.allPrograms = false
                                        else Ui.launcher = false
                                        ev.accepted = true
                                    }
                                    else if (ev.key === Qt.Key_Backspace && text === "" && root.folder !== "") { root.leaveFolder(); ev.accepted = true }
                                    else if (ev.key === Qt.Key_Tab) { root.complete(); ev.accepted = true }
                                    else if (ev.key === Qt.Key_Down) {
                                        root.classicCurrent = Math.min(root.classicItems.length - 1, root.classicCurrent + 1)
                                        ev.accepted = true
                                    } else if (ev.key === Qt.Key_Up) {
                                        root.classicCurrent = Math.max(0, root.classicCurrent - 1)
                                        ev.accepted = true
                                    } else if (ev.key === Qt.Key_Return || ev.key === Qt.Key_Enter) {
                                        if (root.query.trim() !== "") root.accept(root.classicCurrent)
                                        else root.acceptClassic(root.classicCurrent)
                                        ev.accepted = true
                                    }
                                }
                            }
                            MicButton { id: classicMic; height: parent.height; font.pixelSize: Theme.fontNormal; ink: root.glassStart ? Qt.alpha(root.paneInk, 0.7) : Theme.fgDim }
                            Txt {
                                id: searchGlyph
                                text: "⌕"
                                color: root.glassStart ? root.paneInk : Theme.fgDim
                                font.pixelSize: Theme.fontNormal
                                height: parent.height
                            }
                        }
                    }
                }

                Rectangle {
                    Layout.preferredWidth: root.glassStart ? 166 : 192
                    Layout.fillHeight: true
                    color: root.glassStart ? Qt.alpha(Qt.darker(Config.glassTint, 3.2), 0.77) : Theme.bgAlt
                    radius: root.glassStart ? 3 : 0
                    border.width: 1
                    border.color: root.glassStart ? Qt.alpha("white", 0.25) : Theme.lineDim

                    ColumnLayout {
                        id: classicPlaces
                        visible: !root.allPrograms
                        anchors.fill: parent
                        anchors.margins: 7
                        spacing: 2
                        // your picture in a frame of glass, then your name (a click on the picture chooses another)
                        Rectangle {
                            visible: root.glassStart
                            Layout.alignment: Qt.AlignHCenter
                            Layout.topMargin: 2
                            implicitWidth: 72; implicitHeight: 72
                            radius: 6
                            color: Qt.alpha("white", 0.22)
                            border.width: 1; border.color: Qt.alpha("white", 0.7)
                            Rectangle { anchors.fill: parent; anchors.margins: 1; radius: 5; color: "transparent"; border.width: 1; border.color: Qt.alpha("#0a2a44", 0.45) }
                            AvatarDisc { anchors.centerIn: parent; size: 64; square: true; interactive: true; Accessible.name: "Choose your picture"; onClicked: { Ui.launcher = false; Avatar.pick() } }
                        }
                        Txt { Layout.fillWidth: true; Layout.bottomMargin: 4; horizontalAlignment: root.glassStart ? Text.AlignHCenter : Text.AlignLeft; text: Avatar.name || Quickshell.env("USER") || "USER"; font.bold: true; elide: Text.ElideRight; color: root.glassStart ? "white" : Theme.fg }
                        Rectangle { Layout.fillWidth: true; height: 1; color: root.glassStart ? Qt.alpha("white", 0.25) : Theme.lineDim }
                        StartLink { Layout.fillWidth: true; ink: root.glassStart ? "white" : Theme.fg; label: "Documents"; onClicked: { Ui.launcher = false; Icons.openFolder((Quickshell.env("HOME") || "/") + "/Documents") } }
                        StartLink { Layout.fillWidth: true; ink: root.glassStart ? "white" : Theme.fg; label: "Pictures"; onClicked: { Ui.launcher = false; Icons.openFolder((Quickshell.env("HOME") || "/") + "/Pictures") } }
                        StartLink { Layout.fillWidth: true; ink: root.glassStart ? "white" : Theme.fg; label: "Music"; onClicked: { Ui.launcher = false; Icons.openFolder((Quickshell.env("HOME") || "/") + "/Music") } }
                        Rectangle { Layout.fillWidth: true; height: 1; color: root.glassStart ? Qt.alpha("white", 0.25) : Theme.lineDim }
                        StartLink { Layout.fillWidth: true; ink: root.glassStart ? "white" : Theme.fg; label: "Administrative Tools"; onClicked: { Ui.launcher = false; if (!Ui.admin) Ui.toggleAdmin() } }
                        StartLink { Layout.fillWidth: true; ink: root.glassStart ? "white" : Theme.fg; label: "Settings"; onClicked: { Ui.launcher = false; Panels.setOpen("cfg", true) } }
                        StartLink { Layout.fillWidth: true; ink: root.glassStart ? "white" : Theme.fg; label: "Quick Settings"; onClicked: { Ui.launcher = false; Ui.sidebar = true } }
                        Item { Layout.fillHeight: true }
                        ShutdownButton {
                            Layout.fillWidth: true
                            actions: [
                                { label: "Sleep", run: () => { Ui.launcher = false; Quickshell.execDetached(["systemctl", "suspend"]) } },
                                { label: "Restart", run: () => { Ui.launcher = false; Quickshell.execDetached(["systemctl", "reboot"]) } },
                                { label: "Lock", run: () => { Ui.launcher = false; Compositor.lock() } },
                                { label: "Log out", run: () => { Ui.launcher = false; Compositor.logout() } }
                            ]
                            onShutdown: { Ui.launcher = false; Quickshell.execDetached(["systemctl", "poweroff"]) }
                        }
                    }

                    ListView {
                        anchors.fill: parent
                        anchors.margins: 6
                        visible: root.allPrograms
                        clip: true
                        model: root.classicCategoryApps
                        spacing: 2
                        header: Txt {
                            width: ListView.view ? ListView.view.width : 0
                            height: 28
                            text: root.selectedCategory || "APPLICATIONS"
                            color: root.glassStart ? Qt.alpha("white", 0.75) : Theme.fgDim
                            font.bold: true
                            font.pixelSize: Theme.fontSmall
                            elide: Text.ElideRight
                        }
                        delegate: Rectangle {
                            id: classicApp
                            required property var modelData
                            width: ListView.view.width
                            height: 33
                            radius: 4
                            color: classicAppMouse.containsMouse ? (root.glassStart ? Qt.alpha("white", 0.22) : Theme.accent) : "transparent"
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 5
                                anchors.rightMargin: 5
                                spacing: 6
                                AppIcon {
                                    Layout.preferredWidth: 24
                                    Layout.preferredHeight: 24
                                    source: root.iconPathFor(classicApp.modelData.icon)
                                    fallbackText: classicApp.modelData.name
                                ink: root.glassStart ? "white" : classicAppMouse.containsMouse ? Theme.onAccent : Theme.fg
                                }
                                Txt {
                                    Layout.fillWidth: true
                                    text: classicApp.modelData.name
                                    color: root.glassStart ? "white" : classicAppMouse.containsMouse ? Theme.onAccent : Theme.fg
                                    font.pixelSize: Theme.fontSmall
                                    elide: Text.ElideRight
                                }
                            }
                            MouseArea {
                                id: classicAppMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                onClicked: ev => {
                                    if (ev.button === Qt.RightButton) root.appMenuAt(classicApp.modelData, classicAppMouse, ev)
                                    else root.launchApp(classicApp.modelData)
                                }
                            }
                        }
                    }
                }
            }

            // the column browser (the "columns" style)
            Loader {
                id: nbLoader
                Layout.fillWidth: true
                Layout.fillHeight: true
                active: root.nbHome
                visible: root.nbHome
                sourceComponent: ColumnBrowser { launcher: root }
            }

            // ---------------------------------------------------- Search / Apps tabs and the apps grid
            Row {
                visible: root.appsTabOn || (Config.launcherAppsTab && Config.launcherStyle === "palette" && root.appsView)
                spacing: 8
                Repeater {
                    model: [{ label: "Search", apps: false }, { label: "Apps", apps: true }]
                    Btn {
                        required property var modelData
                        label: modelData.label
                        active: root.appsView === modelData.apps
                        onClicked: { root.appsView = modelData.apps; if (!modelData.apps) input.forceActiveFocus() }
                    }
                }
            }
            GridView {
                id: appsGrid
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.appsTabOn && root.appsView
                clip: true
                model: root.apps
                readonly property int tile: 96
                cellWidth: Math.floor(width / Math.max(1, Math.floor(width / tile)))
                cellHeight: 92
                delegate: Item {
                    id: appTile
                    required property var modelData
                    width: appsGrid.cellWidth; height: appsGrid.cellHeight
                    Rectangle {
                        anchors.fill: parent; anchors.margins: 3
                        radius: Theme.radius > 0 ? Math.min(Theme.radius, 14) : 0
                        color: appMouse.containsMouse ? Theme.bgRaised : "transparent"
                        Column {
                            anchors.centerIn: parent; width: parent.width - 8; spacing: 4
                            AppIcon {
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: 44; height: 44
                                source: root.iconPathFor(appTile.modelData.icon)
                                fallbackText: appTile.modelData.name
                                ink: Theme.fg
                            }
                            Txt {
                                width: parent.width
                                text: appTile.modelData.name
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight
                                font.pixelSize: Theme.fontSmall
                            }
                        }
                        MouseArea { id: appMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    onClicked: ev => { if (ev.button === Qt.RightButton) root.appMenuAt(appTile.modelData, appMouse, ev); else root.launchApp(appTile.modelData) } }
                    }
                }
            }

            // ---------------------------------------------------- results
            ListView {
                id: list
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: !root.showJob && !root.richMode && !root.classicHome && !root.plasmaHome && !(root.appsTabOn && root.appsView)
                clip: true
                model: root.results
                currentIndex: root.current
                highlightMoveDuration: 0
                onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)

                Text {                                  // an empty list says why, not a blank (the look review, 2026-12-21)
                    parent: list
                    anchors.centerIn: parent
                    width: parent.width - 40
                    visible: root.results.length === 0 && (root.clipMode || root.query.trim() !== "" && root.folder === "")
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    text: root.clipMode
                        ? (Clipboard.backend === "none" ? "No clipboard history: install cliphist, or run copyq."
                           : root.query.slice(1).trim() === "" ? "Nothing copied yet. What you copy shows here."
                           : "Nothing copied matches “" + root.query.slice(1).trim() + "”.")
                        : "Nothing matches “" + root.query.trim() + "”."
                    color: Theme.fgFaint; font.family: Theme.font; font.pixelSize: Theme.fontSmall
                }

                delegate: Rectangle {
                    id: rowItem
                    required property var modelData
                    required property int index
                    readonly property bool sel: index === root.current
                    readonly property string kind: modelData.kind
                    width: ListView.view.width
                    height: kind === "clip" ? (modelData.image ? 56 : 30) : 34
                    radius: Theme.hl
                    color: sel ? Theme.accent : (rowMouse.containsMouse ? Theme.bgRaised : "transparent")

                    Row {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        spacing: 10
                        ClipThumbnail {
                            id: preview
                            entry: rowItem.modelData
                            anchors.verticalCenter: parent.verticalCenter
                            width: 56; height: 48
                        }
                        AppIcon {
                            letters: root.scanMode && Config.iconStyle === "mono"      // GHOST's own look; another choice of icons in Settings shows here too
                            ink: rowItem.sel ? Theme.onAccent : Theme.fg
                            anchors.verticalCenter: parent.verticalCenter
                            width: 22
                            height: 22
                            visible: rowItem.kind === "app"
                            source: rowItem.kind === "app" ? root.iconPathFor(rowItem.modelData.entry.icon) : ""
                            fallbackText: rowItem.kind === "app" ? rowItem.modelData.name : ""
                        }
                        Txt {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: rowItem.kind === "palette" || rowItem.kind === "cmd"
                            width: 150
                            text: rowItem.kind === "palette"
                                ? rowItem.modelData.name + (rowItem.modelData.entry.arg ? " ‹" + rowItem.modelData.entry.arg + "›" : "")
                                : "$ sh"
                            color: rowItem.sel ? Theme.onAccent : Theme.fg
                            font.bold: true
                            elide: Text.ElideRight
                        }
                        Txt {
                            id: label
                            anchors.verticalCenter: parent.verticalCenter
                            width: rowItem.kind === "clip" ? rowItem.width - 30 - (preview.visible ? preview.width + 10 : 0)
                                 : (rowItem.kind === "palette" || rowItem.kind === "cmd") ? rowItem.width - 190
                                 : rowItem.kind === "app" ? Math.min(labelRoom.wide, rowItem.width - 58 - what.width) : rowItem.width - 40 - (rowItem.modelData.place ? what.width + 10 : 0)
                            elide: rowItem.kind === "web" || rowItem.kind === "siphon" ? Text.ElideMiddle : Text.ElideRight
                            textFormat: Text.PlainText
                            font.pixelSize: rowItem.kind === "clip" ? Theme.fontSmall : Theme.fontNormal
                            text: rowItem.kind === "palette"
                                ? rowItem.modelData.entry.desc + (rowItem.modelData.arg ? "   →  " + rowItem.modelData.arg : "")
                                    + (rowItem.modelData.entry.tty ? "   [admin shell]" : "")
                                : rowItem.kind === "cmd"
                                    ? rowItem.modelData.cmd + (Jobs.interactive(rowItem.modelData.cmd) ? "   [admin shell]" : Jobs.needsPrivilege(rowItem.modelData.cmd) ? "   [password dialog]" : "   [background · " + Jobs.userShell.split("/").pop() + "]")
                                : rowItem.modelData.name
                            color: rowItem.sel ? Theme.onAccent : (rowItem.kind === "palette" ? Theme.fgDim : Theme.fg)
                            font.bold: rowItem.sel && rowItem.kind !== "palette"
                        }
                        Txt {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: rowItem.kind === "app" && !root.scanMode
                            text: rowItem.kind === "app" ? (rowItem.modelData.entry.genericName || "") : ""
                            color: rowItem.sel ? Theme.onAccent : Theme.fgDim
                            font.pixelSize: Theme.fontSmall
                        }
                    }

                    // the texts' own widths: the implicitWidth of an eliding Text changes with the width it is given, and loops
                    TextMetrics { id: labelRoom; readonly property real wide: Math.ceil(advanceWidth) + 1; font: label.font; text: rowItem.kind === "app" ? label.text : "" }
                    TextMetrics { id: whatRoom; readonly property real wide: Math.ceil(advanceWidth) + 1; font: what.font; text: what.visible ? what.text : "" }
                    Txt {                                   // at the row's far edge: a file's folder; beside the card, what an application is
                        id: what
                        anchors.right: parent.right; anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        visible: !!rowItem.modelData.place || root.scanMode && rowItem.kind === "app"
                        width: visible ? Math.min(whatRoom.wide, rowItem.width * 0.45) : 0
                        text: rowItem.kind === "app" ? (rowItem.modelData.entry.genericName || "") : rowItem.modelData.place || ""
                        textFormat: Text.PlainText
                        color: rowItem.sel ? Theme.onAccent : Theme.fgDim
                        font.pixelSize: Theme.fontSmall
                        elide: rowItem.modelData.place ? Text.ElideMiddle : Text.ElideRight
                    }

                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        preventStealing: rowItem.kind === "file"
                        onPressed: ev => root.carry.pressed(rowItem.modelData, ev)
                        onPositionChanged: ev => root.carry.moved(rowMouse, ev)
                        onClicked: ev => {
                            if (ev.button === Qt.RightButton) { root.thingMenu(rowItem.modelData, rowMouse.mapToItem(null, ev.x, ev.y)); return }
                            root.accept(rowItem.index)
                        }
                    }
                }
            }

            RowLayout {
                visible: root.scanMode
                Layout.fillWidth: true
                Txt { Layout.fillWidth: true; text: "↑↓ select   ⏎ run   " + (root.mayLookInside ? "tab: look inside   " : root.folder !== "" ? "backspace: leave   " : "right click: more   ") + "esc close"; color: Theme.fgFaint; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
                Txt { text: root.results.length === 0 ? "no match" : (root.current + 1) + " / " + root.results.length; color: Theme.fgDim; font.pixelSize: Theme.fontSmall }
            }

            RowLayout {
                id: descentFoot
                visible: root.descentMode
                Layout.fillWidth: true
                Txt { Layout.fillWidth: true; text: "⏎ enter   ← back   esc " + (root.query !== "" ? "clear" : root.levels > 0 ? "back" : "close"); color: Theme.fgFaint; font.pixelSize: Theme.fontSmall; elide: Text.ElideRight }
                Txt {
                    readonly property var column: root.descentMode ? lgLoader.item : null
                    text: !column || column.activeList.length === 0 ? "" : ((column.searching ? column.searchIndex : column.menuIndex) + 1) + " / " + column.activeList.length
                    color: Theme.fgDim; font.pixelSize: Theme.fontSmall
                }
            }

            // ---------------------------------------------------- job output
            JobsPane {
                id: jobsPane
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: root.showJob
                onBack: { root.showJob = false; input.forceActiveFocus() }
            }
            Binding { target: Jobs; property: "watching"; value: root.visible && root.showJob }
        }

        Crt { anchors.fill: parent; z: 50; running: root.visible }
    }
}
