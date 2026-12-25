//@ pragma UseQApplication
//@ pragma ShellId zoria
//@ pragma NativeTextRendering
// shell.qml — ZORIA desktop on labwc; the KWin backend is retained for migration rollback.
// The pragma above is required for tray menus (platform menus need QApplication).
//
// Run:      qs -c zoria
// Control:  qs -c zoria ipc call launcher toggle
//           qs -c zoria ipc call admin toggle
//           qs -c zoria ipc call control toggle
//           qs -c zoria ipc call media toggle
//           qs -c zoria ipc call clipboard toggle
//           qs -c zoria ipc call screenshot region | regionClip | full
//           qs -c zoria ipc call night toggle
import QtQuick
import Quickshell
import Quickshell.Wayland
import Quickshell.Io
import "modules/desktop/snow.js" as Snow
import qs.config
import qs.components
import qs.services
import qs.modules.bar
import qs.modules.dock
import qs.modules.notifications
import qs.modules.sidebar
import qs.modules.osd
import qs.modules.launcher
import qs.modules.help
import qs.modules.admin
import qs.modules.visualizer
import qs.modules.desktop
import qs.modules.scan
import qs.modules.shot
import qs.modules.panels
import qs.modules.lock
import qs.modules.quicklook
import qs.modules.cart

ShellRoot {
    id: root
    // when this generation of the shell finished building (inspect reports it: a preset switch is through when it changes)
    property real loadedAt: 0
    Component.onCompleted: { loadedAt = Date.now(); Duties.keeper; Agenda.feeds; FetchLogo.target; Sonar.active; RavenDrive.keeper; Support.due }       // Duties: awake from the start, it is what reminds; RavenDrive starts the drive; FetchLogo: the fetch shows the preset; Sonar: SONAR is an application of its own, and only the shell reads (without zoriafs nothing else woke it)

    // global shortcuts arrive from the KWin script kwin/zoria-shortcuts
    // The migrated installation must not silently recreate removed KDE integrations.
    FileView {
        path: (Quickshell.env("XDG_CONFIG_HOME") || Quickshell.env("HOME") + "/.config") + "/zoria/labwc-migrated"
        printErrors: false
        watchChanges: true
        onLoaded: if (!Compositor.nativeSession && Quickshell.env("ZORIA_ALLOW_KWIN") !== "1") Qt.quit()
    }
    readonly property var hotkeys: Hotkeys
    readonly property var plugins: Plugins
    readonly property var appTheme: AppTheme      // the live look, written for the shell's own programs (DRAGNET, INDEX, the music player)
    // A preset switch reloads the whole shell on purpose (services/Settings.qml): Quickshell's own "Config reloaded"
    // box is a developer's notice, not for that. A reload that fails still shows its box.
    Connections {
        target: Quickshell
        function onReloadCompleted() { Quickshell.inhibitReloadPopup() }
    }

    // The installed shell while its package is updated: Quickshell loads at the first changed file, when half of them are still
    // the old ones, and that failed with an error box (release 15). Here it waits until the files have been still for five
    // seconds and loads once. A checkout keeps Quickshell's own watch: every edit shows at once there.
    readonly property bool installed: String(Quickshell.shellDir).startsWith("/usr/") || (Quickshell.env("ZORIA_TEST") === "1" && Quickshell.env("ZORIA_TEST_INSTALLED") === "1")
    Binding { target: Quickshell; property: "watchFiles"; value: false; when: root.installed }
    FileView {
        path: root.installed ? Quickshell.shellPath("shell.qml") : ""
        watchChanges: root.installed
        printErrors: false
        onFileChanged: updated.restart()
    }
    Timer { id: updated; interval: 5000; onTriggered: ShellLock.reload(false) }

    // The bar and the dock are made once the settings are in. Quickshell does not push a layer margin that changes to 0
    // to the compositor, so a bar built with the default margin (8) would keep it on every preset whose margin is 0.
    Variants {
        id: bars
        model: !Settings.loaded || Debug.off("bar") || Config.barOff || Config.barStyle === "deskpanel" ? [] : Quickshell.screens
        Bar {}
    }
    // HALCYON's front panel (modules/bar/DeskPanel.qml): a box of tiles in the middle of the bottom edge, in the bar's place
    Variants {
        id: deskPanels
        model: Settings.loaded && !Debug.off("bar") && Config.barStyle === "deskpanel" ? Quickshell.screens : []
        DeskPanel {}
    }

    Variants {
        id: docks
        // no dock of its own where the dock style says so: "none", and "taskstrip" (the bar's strip of tasks is the dock)
        model: !Settings.loaded || Debug.off("dock") || (Config.desktopLayout !== "panel+dock" && Config.desktopLayout !== "separate")
               || Config.dockStyle === "none" || Config.dockStyle === "taskstrip"
               || Config.barStyle === "deskpanel" ? [] : Quickshell.screens      // the desk panel has its own launchers (ROADMAP 81)
        Dock {}
    }

    SystemClock {
        id: season
        enabled: Config.snowMode === "winter"
        precision: SystemClock.Hours
    }
    readonly property var snowyScreens: Settings.loaded && Compositor.nativeSession && Config.snowMode !== "off"
        && Snow.enabled(Config.snowMode, season.date.getMonth(), ShellLock.locked, SysMon.batStatus === "Discharging", Config.reducedMotion)
        ? Snow.screens(Quickshell.screens, Windows.nativeWindows.filter(w => w.fullscreen
            && (w.activated || (Windows.frontSource && Windows.frontSource.onFront(w))))) : []
    Binding {
        target: Windows.hypr
        property: "snowWatch"
        when: !!Windows.hypr
        value: root.snowyScreens.length > 0
    }
    Variants {
        model: root.snowyScreens
        DesktopSnow {
            surfaces: [...bars.instances, ...deskPanels.instances, ...docks.instances]
        }
    }
    IpcHandler {
        // a word about support (services/Support.qml): what it knows, and an account made older for a test
        target: "support"
        function supportState(): string { return Support.report() }
        function supportAge(days: int): string { Support.first = Date.now() - days * Support.day; Support.check(); return Support.report() }
    }
    IpcHandler {
        target: "snow"
        function status(): string { return JSON.stringify({ mode: Config.snowMode, outputs: root.snowyScreens.map(s => s.name) }) }
        function mode(value: string): string {
            if (!["off", "on", "winter"].includes(value)) return "expected off, on or winter"
            Settings.setConfig("snowMode", value)
            return Config.snowMode
        }
        function toggle(): void { Settings.setConfig("snowMode", Config.snowMode === "off" ? "on" : "off") }
    }
    IpcHandler {
        target: "penguins"
        function status(): string { return Penguins.report() }
        function count(value: int): string { Settings.setConfig("penguinCount", Math.max(1, Math.min(40, value))); return String(Config.penguinCount) }
        function toggle(): void { Penguins.toggle() }
    }

    Variants { model: Compositor.nativeSession ? Quickshell.screens : []; DesktopIcons {} }
    // widgets on the desktop, each a window of its own, and the edit mode that arranges them (services/DeskWidgets.qml)
    Variants { model: Settings.loaded && Compositor.nativeSession ? DeskWidgets.items.map(w => w.id) : []; DeskWidgetWindow {} }
    Variants { model: Compositor.nativeSession && DeskWidgets.editing ? Quickshell.screens : []; DesktopEditor {} }
    // panels of your own on any edge, on every screen (ROADMAP Open work 7.2)
    Variants {
        id: userPanels
        model: Settings.loaded && Compositor.nativeSession && !Debug.off("bar")
            ? [].concat(...DeskWidgets.userPanels.map(p => Quickshell.screens.map(s => p.id + "@" + s.name))) : []
        UserPanel {}
    }
    IpcHandler {
        target: "desk"
        // tests (tests/test_desk_widgets.py): the widgets, the edit mode, and what its buttons do
        function state(): string { return JSON.stringify({ editing: DeskWidgets.editing, selected: DeskWidgets.selected, snap: DeskWidgets.snap, block: DeskWidgets.block, undo: DeskWidgets.history.length, widgets: DeskWidgets.items }) }
        function edit(): void { DeskWidgets.enter("") }
        function done(): void { DeskWidgets.leave() }
        function add(kind: string, x: int, y: int): string { return DeskWidgets.add(kind, "", x, y) }
        function move(id: string, x: int, y: int): void { DeskWidgets.commit(id, { x, y }) }
        function resize(id: string, w: int, h: int): void { DeskWidgets.commit(id, { w: Math.max(DeskWidgets.minSize, w), h: Math.max(DeskWidgets.minSize, h) }) }
        function remove(id: string): void { DeskWidgets.remove(id) }
        function select(what: string): void { DeskWidgets.selected = what }
        function set(key: string, value: string): void { let v = value; try { v = JSON.parse(value) } catch (e) {} DeskWidgets.setSetting(key, v) }
        function undo(): bool { return DeskWidgets.undo() }
        function panels(): string { return JSON.stringify({ panels: DeskWidgets.panels, areas: DeskWidgets.panelAreas, barOrder: Config.barOrder }) }
        function addPanel(edge: string): string { return DeskWidgets.addPanel(edge) }
        function setPanel(id: string, change: string): void { DeskWidgets.setPanel(id, JSON.parse(change)) }
        function removePanel(id: string): void { DeskWidgets.removePanel(id) }
        function moveGroup(group: string, by: int): void { DeskWidgets.moveGroup(group, by) }
        function layout(key: string): bool { return DeskWidgets.applyLayout(key) }
        // Edit Desktop: where a button of the strip ("strip copy") or a tile of the shelf ("tile clock") is on the screen
        function part(name: string): string { DeskWidgets.partAt = null; DeskWidgets.partAsked(name); return JSON.stringify(DeskWidgets.partAt) }
        // Edit Desktop: a block put somewhere else, as a drag does ("before bat", "after clock", "middle 0", "index 2")
        function place(from: string, name: string, index: int, to: string, at: string): bool {
            const w = at.split(" "), o = {}
            o[w[0]] = w[0] === "before" || w[0] === "after" ? w[1] : Number(w[1])
            return DeskWidgets.place(from, name, index, to, o)
        }
        // Edit Desktop: where a panel ("bar", "dock", "p1") stands and its blocks, on the screen
        function blocks(id: string): string { const k = Object.keys(DeskWidgets.holders).find(x => x.split("@")[0] === id); const h = k ? DeskWidgets.holders[k] : null; return JSON.stringify(h ? { area: h.place(), blocks: h.blockRects() } : null) }
        // the bar's top-level items, left to right, by group (modules/bar/Bar.qml arrange())
        function barGroups(): string { return JSON.stringify(bars.instances.length ? bars.instances[0].groupsShown() : []) }
        // 7.2: the status island's chips as the bar shows them, moving one, and a click on a block of a panel of yours
        function statusChips(): string { return JSON.stringify(bars.instances.length ? bars.instances[0].chipsShown() : []) }
        function moveChip(chip: string, by: int): void { DeskWidgets.moveChip(chip, by) }
        function barFrame(): string { const b = bars.instances[0]; return b ? JSON.stringify({ edge: b.edge, w: b.width, h: b.height, keeps: b.keeps, thick: b.thick, transient: b.transientVisible }) : "{}" }
        function panelBlock(id: string, kind: string): string { const p = userPanels.instances.find(x => x.panelId === id); return JSON.stringify(p ? p.blockRect(kind) : null) }
        function panelClick(id: string, kind: string): bool { const p = userPanels.instances.find(x => x.panelId === id); return !!p && p.clickBlock(kind) }
        function panelPopup(id: string): string { const p = userPanels.instances.find(x => x.panelId === id); return JSON.stringify({ popup: Ui.popup, from: Ui.popupFrom, shown: p ? p.shownPopup() : "", anchor: Ui.anchorOf("calendar"), area: p ? DeskWidgets.panelAreas[p.modelData] || null : null }) }
        function snap(x: int, y: int, w: int, h: int): string { return JSON.stringify(DeskWidgets.snapRect("", { x, y, w, h }, Quickshell.screens[0].name, Quickshell.screens[0].width, Quickshell.screens[0].height)) }
    }
    Variants {
        model: Compositor.nativeSession ? WorkspaceTerms.workspaces : []
        WorkspaceTerminal {}
    }
    LazyLoader {
        id: rabbit
        active: Settings.loaded && Compositor.nativeSession && Config.desktopHare
        DesktopHare {}
    }
    // the rabbit under the desktop: "" while it is hidden; what a key of yours, or a test, can ask of it
    IpcHandler {
        target: "rabbit"
        function state(): string { return rabbit.item ? rabbit.item.state() : "" }
        function toggle(): void { if (rabbit.item) rabbit.item.toggle() }
        function act(what: string): void { if (rabbit.item) rabbit.item.care(what) }       // give, play, leave, wake, stroke, hide; back: you are, and it greets you
    }
    Variants { model: Compositor.nativeSession && Config.desktopHints ? Quickshell.screens : []; DesktopHints {} }
    Popups {}
    // CONTROL comes in two builds; only the one the preset uses exists (the other was built for nothing)
    LazyLoader { active: !Config.prefsPanes; Sidebar {} }
    LazyLoader { active: Config.prefsPanes; ControlPrefs {} }
    Osd {}
    ContextMenu {}
    Screensaver {}
    WindowSwitcher { id: windowSwitcher }
    WorkspaceSwitcher { id: workspaceSwitcher }
    // The launcher is the heaviest thing the shell builds (every application, its icon, the menus of every preset): built
    // at the start it held the bar back for seconds (5.3 s against 0.6 s without it, in a test session). So the bar
    // comes first; the launcher is built in the background a moment later, or at once when it is asked for sooner.
    LazyLoader {
        id: launcherLoader
        property bool wanted: false
        activeAsync: wanted
        Launcher {}
        onItemChanged: if (item && Ui.launcher) { Ui.launcher = false; Qt.callLater(() => { Ui.launcher = true }) }     // it opens as if asked now
    }
    Timer { interval: 1200; running: Settings.loaded && !launcherLoader.wanted; onTriggered: launcherLoader.wanted = true }
    Connections { target: Ui; function onLauncherChanged() { if (Ui.launcher && !launcherLoader.item) { launcherLoader.wanted = true; launcherLoader.active = true } } }
    PanelLoader { wanted: Ui.help; CheatSheet {} }
    PanelLoader { wanted: Voice.phase !== ""; linger: 30000; VoiceStrip {} }         // what you say, on its way into a field
    PanelLoader { wanted: Ui.session; linger: 30000; SessionScreen {} }
    PanelLoader { wanted: Ui.menu; linger: 60000; EverythingMenu {} }
    PanelLoader { wanted: Scan.wanted; linger: 60000; ScanOverlay {} }        // the window scanner and the window menu
    PanelLoader { wanted: ShotPick.active; linger: 60000; ShotPicker {} }     // what a screenshot is of, pointed at
    PanelLoader { wanted: Ui.dropConsole; sticky: true; Console {} }            // stays once built: its shell keeps running
    PanelLoader { wanted: Ui.welcome; Welcome {} }
    PanelLoader { wanted: QuickLook.shown; linger: 30000; QuickLookWindow {} }      // the quick look (ROADMAP 29)
    PanelLoader { wanted: Cart.active; linger: 60000; CartScreen {} }          // CART, the couch screen (services/Cart.qml)
    PanelLoader { wanted: Settings.safeNotice; linger: 1000; SafeNotice {} }      // safe mode: what happened, and the way back
    PanelLoader { wanted: Ui.taskList; TaskList {} }
    PanelLoader { wanted: Ui.admin; sticky: true; AdminPanel {} }       // stays once built: its terminal may be running
    LazyLoader { active: Config.visualizerDesktop; AudioHud {} }

    // floating panels (bar → PANELS, launcher >timer >notes >netmon >dl >sched; diagnostics live in the admin panel),
    // each built when first opened and let go two minutes after it closes (components/PanelLoader.qml)
    PanelLoader { wanted: Panels.isOpen("media") && !Panels.hosted("media"); MediaPanel {} }
    PanelLoader { wanted: Panels.isOpen("timer") && !Panels.hosted("timer"); TimerPanel {} }
    PanelLoader { wanted: Panels.isOpen("notes") && !Panels.hosted("notes"); NotesPanel {} }      // its own process (app.qml)
    PanelLoader { wanted: Panels.isOpen("net") && !Panels.hosted("net"); NetPanel {} }
    PanelLoader { wanted: Panels.isOpen("sched") && !Panels.hosted("sched"); SchedPanel {} }
    PanelLoader { wanted: Panels.isOpen("commands"); CommandsPanel {} }
    PanelLoader { wanted: Panels.isOpen("wires"); PatchbayPanel {} }              // PATCHBAY, the cables (services/Cables.qml)
    PanelLoader { wanted: Panels.isOpen("cfg") && !Panels.hosted("cfg"); SettingsPanel {} }       // hosted: the Settings application is the one window
    PanelLoader { wanted: Panels.isOpen("windows"); WindowPanel {} }
    LazyLoader { active: Avatar.cropping; AvatarCrop {} }                         // framing your picture (services/Avatar.qml)
    PanelLoader { wanted: Panels.isOpen("raven") && !Panels.hosted("raven"); RavenPanel {} }              // RAVEN, files over the network (services/Raven.qml)
    readonly property var netMon: NetMon      // upload alert runs even with the panel closed
    readonly property var clipboard: Clipboard   // from the start: the history keeps copies made before its panel opens
    readonly property var journal: Journal       // from the start: STRATA keeps the day whether or not its panel was opened
    readonly property var cables: Cables         // from the start: a cable works with its panel closed
    readonly property var shortcuts: Shortcuts // user key bindings (TUNER → SHORTCUTS)
    readonly property var sysadmin: Sysadmin   // from the start: the first click must know whether the program is there
    readonly property var recorder: Rec        // screen recording lives as long as the shell
    readonly property var lockInfo: Lock       // feeds the ZORIA lock screen
    LockScreen {}                              // the shell's own session lock (GHOST's identity scan, services/ShellLock.qml)
    // hosted applications (app.qml) wear what the shell wears: tell them when it changes (services/HostLook.qml)
    Connections { target: Settings; function onValuesChanged() { HostLook.changed() } }
    Connections { target: Themes; function onCurrentChanged() { HostLook.changed() } }
    Connections { target: Theme; function onBgChanged() { HostLook.changed() } function onFgChanged() { HostLook.changed() } function onAccentChanged() { HostLook.changed() } }
    readonly property var themes: Themes       // colour packs + pushing them out
    readonly property var wallpaper: Wallpaper
    readonly property var zoriaFs: ZoriaFs     // FUSE3 desktop filesystem, STYX router & namespaces

    Variants {
        model: Compositor.nativeSession ? Quickshell.screens : []
        PanelWindow {
            required property var modelData
            screen: modelData
            anchors { top: true; bottom: true; left: true; right: true }
            exclusionMode: ExclusionMode.Ignore
            WlrLayershell.layer: WlrLayer.Background
            WlrLayershell.namespace: "zoria-wallpaper"
            // a living one is SCRIM's to draw, on a surface that takes no clicks: this one gives way to it and keeps the mouse
            // Never declared opaque: a click on the desktop brings this surface before SCRIM's, and a compositor draws nothing
            // under an opaque one (old frames flickered there and the pointer left a trail). It cannot be changed later.
            surfaceFormat.opaque: false
            color: Scenes.shows ? "transparent" : Theme.desktop.a === 0 ? Theme.bg : Theme.desktop
            // The wallpaper handles the same composable menu on every native backend.
            MouseArea {
                id: desktopMouse
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                // the bare desktop is this same program, so the compositor leaves an open bar popup alone: a left click
                // here only shuts it, any other click shuts it and does its own work too
                onPressed: ev => {
                    const open = Ui.popup !== ""
                    if (open) Ui.popupClosed(Ui.popup)
                    if (!open || ev.button !== Qt.LeftButton) Menus.desktopClick(ev.button, ev.x, ev.y, modelData)
                }
                onDoubleClicked: ev => { if (ev.button === Qt.LeftButton) Menus.desktopCall(ev.x, modelData) }
                // the compositor has the middle button (the window menu): over the bare desktop it is the desktop's
                hoverEnabled: true
                onContainsMouseChanged: Ui.middleHover(desktopMouse, containsMouse, () => Menus.desktopClick(Qt.MiddleButton, desktopMouse.mouseX, desktopMouse.mouseY, modelData))
            }
            // decoded at the screen's size, not the file's: a 6000 x 4000 photo is 96 MB in memory at full size
            Image { id: backdrop; anchors.fill: parent; visible: !Scenes.shows; source: Wallpaper.shown ? "file://" + Wallpaper.shown : ""; fillMode: Image.PreserveAspectCrop; asynchronous: true
                    sourceSize.width: width; sourceSize.height: height }
            SceneDetails {
                anchors.fill: backdrop
                picture: Wallpaper.scene === "" && Wallpaper.shown === Wallpaper.presetPicture ? Config.presetWallpaper : ""
                animate: scene !== "" && backdrop.status === Image.Ready && Config.wallpaperDetails
                    && !Config.reducedMotion && !ShellLock.locked && SysMon.batStatus !== "Discharging"
                    && !Windows.nativeWindows.some(w => w.fullscreen && !w.minimized
                        && (w.activated || (Windows.frontSource && Windows.frontSource.onFront(w)))
                        && w.screens.indexOf(modelData) >= 0)
            }
            AuroraLayer { anchors.fill: parent; visible: Config.auroraOn }
        }
    }
    IpcHandler {
        target: "action"
        function preset(name: string): bool { const p = Settings.presets.find(p => p.name === name); if (!p) return false; Settings.applyPreset(p); return true }
        function window(operation: string, appId: string): bool {
            const w = Windows.nativeWindows.find(w => w.appId === appId)
            if (!w) return false
            if (operation === "activate") Windows.activate(w)
            else if (operation === "minimize") Windows.minimize(w)
            else if (operation === "maximize") w.maximized = true
            else if (operation === "close") w.close()
            else return false
            return true
        }
        // what the window scanner sees and has open (tests/test_complete.py, ScannerAndWindowMenu)
        function dockShown(): bool { return Ui.dockShown }
        function safeState(): string { return JSON.stringify({ safe: Settings.safe, notice: Settings.safeNotice, aside: Settings.safeAside, preset: Config.presetName }) }
        function safeRestore(): void { Settings.safeRestore() }
        function safeKeep(): void { Settings.safeKeep() }
        function voiceState(): string { return JSON.stringify({ phase: Voice.phase, into: Voice.into, trouble: Voice.trouble, latched: Voice.latched, bars: Voice.levels.length }) }      // tests/voice.py
        function launcherState(): string { return JSON.stringify({ asked: Ui.launcher, built: !!launcherLoader.item, shown: !!launcherLoader.item && launcherLoader.item.visible, folder: launcherLoader.item ? launcherLoader.item.folder : "" }) }
        function scanState(): string { return JSON.stringify({ scanner: Ui.scanner, wanted: Scan.wanted, ready: Scan.ready, pending: Scan.pendingFocused, backend: Scan.backend, target: Scan.target, menuFor: Scan.menuFor, menuOutput: Scan.menuOutput, menuX: Scan.menuX, menuY: Scan.menuY, focusedOutput: Scan.focusedOutput, can: Scan.can, windows: Scan.windows.map(w => ({ id: w.id, app: w.app, output: w.output, x: w.x, y: w.y, w: w.w, h: w.h, pid: w.pid, cpu: w.cpu, focused: w.focused, ws: w.ws, floating: w.floating, pinned: w.pinned })), heaviest: Scan.heaviest ? Scan.heaviest.id : "" }) }
        function scanAct(key: string, id: string, arg: string): void { const w = Scan.find(id); if (w) Scan.run(key, w, arg === "" ? undefined : arg) }
        // SONAR (tests/sonar_panel.py): what the panel reads, and choosing and staging as its buttons do (never Apply)
        function sonarState(): string { return JSON.stringify({ ready: Sonar.ready, hosts: Sonar.hosts.length, programs: Sonar.programs.map(p => p.prog), fresh: Sonar.hosts.filter(h => h.new).length, listen: Sonar.listen.map(l => l.port + "/" + l.proto + ":" + l.verdict), firewall: { present: Sonar.firewall.present, active: Sonar.firewall.active, incoming: Sonar.firewall.incoming, rules: (Sonar.firewall.rules || []).length }, selected: Sonar.selected, program: Sonar.program, staged: Sonar.staged.map(s => s.ip), style: Config.scannerStyle }) }
        function sonarSelect(prog: string, ip: string): void { const h = Sonar.hosts.find(x => x.prog === prog && x.ip === ip); if (h) Sonar.select(h) }
        function sonarStage(ip: string): void { const h = Sonar.hosts.find(x => x.ip === ip); Sonar.stage(ip, h ? Sonar.label(h) : ip, Sonar.isBlocked(ip)) }
        function scanMenu(id: string, x: real, y: real): void { const w = Scan.find(id); if (w) Scan.openMenu(w.id, w.output, x, y) }
        function inspect(): string { return JSON.stringify({ backend: Compositor.backend, windows: Windows.windows.length, workspace: KWin.current, count: KWin.count, icons: Settings.iconThemes.map(i=>i.value), terminal: TerminalTheme.profile, launcherOpen: Ui.launcher, launcherPrefix: Ui.launcherPrefix, notifs: Notifs.history.length, workspaceSwitcherOpen: Ui.workspaces, workspaceSwitcherSelected: workspaceSwitcher.selected, dpr: Quickshell.screens.length ? Quickshell.screens[0].devicePixelRatio : 0, barMargin: Config.barMargin, barHeight: Config.barHeight, barStyle: Config.barStyle, loadedAt: root.loadedAt, settingsReady: Settings.loaded, settingsError: Settings.settingsError, screen: Quickshell.screens.length ? [Quickshell.screens[0].width, Quickshell.screens[0].height] : [] }) }
        function run(value: string): void { Shortcuts.run(value) }
        // PARTS (PRESETS 0.15): where each slot's values come from, one slot taken from another preset, and the knobs that differ
        function parts(): string { const o = {}; for (const s of Settings.slots) o[s.id] = Settings.slotSource(s.id); return JSON.stringify(o) }
        function slot(id: string, preset: string): bool { if (!Settings.presetByName(preset.replace(/_/g, " "))) return false; Settings.applySlot(id, preset.replace(/_/g, " ")); return true }
        function overrides(): string { return JSON.stringify(Settings.overrides().map(e => e.id)) }
        // set one TUNER value through the same path as the panel: setting("config.appearance", "dark"); numbers and JSON are parsed
        function setting(id: string, value: string): bool {
            const item = Settings.schema.find(i => Settings.id(i) === id)
            if (!item) return false
            let v = value
            try { v = JSON.parse(value) } catch (e) {}
            Settings.set(item, v)
            return true
        }
        function get(id: string): string { const item = Settings.schema.find(i => Settings.id(i) === id); if (!item) return ""; const v = Settings.get(item); return JSON.stringify(item.type === "color" ? String(v) : v) }
        // a click on the empty desktop, for tests: menu("right", 300, 200) -> the labels of the menu it opens
        function menu(button: string, x: int, y: int): string {
            if (button === "session") Menus.open(Menus.session(), x, y, null, "session")      // the panel's session button
            else Menus.desktopClick(button === "middle" ? Qt.MiddleButton : button === "left" ? Qt.LeftButton : Qt.RightButton, x, y, null)
            return JSON.stringify(Menus.items.map(i => i ? i.label : "-"))
        }
        function dockList(): string { return JSON.stringify(Windows.dockWindows.map(w => ({ title: String(w.id.title) }))) }
        function pins(): string { return JSON.stringify(Pins.current) }                       // the dock's pins on the workspace in front
        function pin(key: string): void { Pins.toggle(key) }
        // STRATA's checklist for the shell's own programs (INDEX: scripts/index-remind.sh): a task, its time, the file it is about
        function taskAdd(text: string, day: string): string { return Duties.addTask(text, day) }
        function dutyAt(id: string, at: string): bool { if (at === "") { Duties.setAt(id, ""); return true } return Duties.setWhen(id, at) }
        function dutyFile(id: string, path: string): void { Duties.setFile(id, path) }
        // ROADMAP 70: an application on the desktop, a picture of your own for it, and what a right click on it offers
        function deskShortcut(id: string, on: bool): void { Icons.setOnDesk(id, on) }
        function ownIcon(id: string, path: string): void { Icons.setOwn(id, path) }
        function iconOf(id: string): string { const e = DesktopEntries.byId(id) || DesktopEntries.heuristicLookup(id); return Icons.resolve(e ? e.icon : "", id) }
        function appMenu(id: string): string { return JSON.stringify(Icons.appMenu(DesktopEntries.byId(id)).map(i => i ? i.label : "-")) }
        // TASKS as it lists them (ROADMAP 63): the previous window first, each with the workspace it is on
        function taskList(): string { return JSON.stringify(Windows.byRecency(Windows.windows).filter(w => w.id !== Windows.tasksFrom).map(w => ({ title: String(w.id.title), app: w.cls, place: Windows.workspaceLabel(w.id), minimized: Windows.isMinimized(w.id) }))) }
        function windowList(): string { return JSON.stringify(Windows.windows.map(w => ({ title: String(w.id.title), minimized: Windows.isMinimized(w.id), active: w.id === Windows.activeId }))) }
        function minimizeTitle(title: string): bool { const w = Windows.windows.find(w => String(w.id.title) === title); if (!w) return false; Windows.minimize(w.id); return true }
        function focusTitle(title: string): bool { const w = Windows.windows.find(w => String(w.id.title) === title); if (!w) return false; Windows.activate(w.id); return true }   // bring one window to the front, by title
        function menuPick(label: string): bool { const e = Menus.items.find(i => i && i.label === label); if (!e) return false; Menus.activate(e); return true }
        function switcher(): string { return JSON.stringify({ open: windowSwitcher.open, focused: windowSwitcher.focused, index: windowSwitcher.index, titles: windowSwitcher.list.map(w => String(w.id.title)) }) }
        function themeFromWallpaper(path: string): bool { Themes.fromWallpaper(path); return true }      // "FROM WALLPAPER", for a given picture
        function goBack(): bool { return Settings.revertPreset() }
        // framing a picture (modules/help/AvatarCrop.qml): offer a file, read what is framed, take it or leave it
        function avatarOffer(path: string): void { Avatar.offer(path) }
        function avatarCrop(x: int, y: int, side: int): void { Avatar.frame(x, y, side) }
        function avatarCancel(): void { Avatar.cancelCrop() }
        function avatarState(): string { return JSON.stringify({ cropping: Avatar.cropping, candidate: Avatar.candidate, width: Avatar.candidateW, height: Avatar.candidateH, path: Avatar.path, chosen: Avatar.chosen, status: Avatar.status }) }
        function avatar(path: string): void { Avatar.set(path) }       // your picture ("" = ~/.face or the account's)           // the REVERT button: the state before the last preset
        function fkey(n: int): void { FKeys.press(n) }
        function hotkey(value: string): void { Hotkeys.run(value) }
    }
    IpcHandler {
        // the volume of each application, playing or not (services/Audio.qml); app = its PipeWire application.name
        target: "appvolume"
        function refresh(): void { Audio.refreshApps() }
        function idle(): string { return JSON.stringify(Audio.knownApps.map(k => [k, Audio.appVolume(k)])) }
        function playing(): string { return JSON.stringify(Audio.streams.map(n => [Audio.appKey(n), n.audio ? Math.round(n.audio.volume * 100) / 100 : -1])) }
        function set(app: string, percent: int): void { Audio.setAppVolume(app, percent / 100) }
        function saved(): string { return JSON.stringify(Config.audioAppVolumes || {}) }
    }
    IpcHandler {
        // muted applications (services/Notifs.qml): their notices never pop up; app = the group key (desktop entry or name)
        target: "notifs"
        function mute(app: string): void { Notifs.setMuted(app, true) }
        function unmute(app: string): void { Notifs.setMuted(app, false) }
        function muted(): string { return JSON.stringify(Config.notifMuted || []) }
        function apps(): string { return JSON.stringify(Notifs.groupKeys) }
        function popups(): string { return JSON.stringify(Notifs.visiblePopups.filter(n => !n.isReceipt).map(n => Notifs.groupKey(n))) }
        // answer the newest notice of an application (or of any that takes an answer): its field opens, with the keyboard
        function reply(app: string): string {
            const n = Notifs.visiblePopups.concat(Notifs.history.slice().reverse()).find(n => Notifs.canReply(n) && (app === "" || Notifs.groupKey(n) === app.toLowerCase()))
            if (!n) return "none"
            if (Notifs.visiblePopups.indexOf(n) < 0) Notifs.popups = [n].concat(Notifs.visiblePopups)
            Notifs.startReply(n)
            return Notifs.groupKey(n)
        }
        function clear(): void { Notifs.clearAll() }
        function dismiss(app: string): void { Notifs.dismissGroup(app.toLowerCase()) }
        function replies(): string {
            return JSON.stringify({ writing: Notifs.replying ? Notifs.groupKey(Notifs.replying) : "", draft: Notifs.draftOf(Notifs.replying),
                                    takes: Notifs.history.map(n => Notifs.canReply(n)), left: Notifs.visiblePopups.filter(n => n.isReceipt).map(n => ({ app: n.appName, text: n.text, mode: n.mode })) })
        }
    }
    IpcHandler {
        // the critical warnings (services/Alerts.qml): what holds now, and a warning of one's own for a test or a script
        target: "alerts"
        function list(): string { return JSON.stringify({ active: Alerts.active, pending: Alerts.pending.map(a => a.key), shown: Alerts.shown.map(a => a.key), inBar: Alerts.inBar.map(a => a.key) }) }
        function inject(key: string, short: string, title: string, text: string): void { Alerts.inject(key, short, title, text) }
        function clear(): void { Alerts.clearInjected() }
        function acknowledge(key: string): void { Alerts.acknowledge(key) }
        function toggle(): void { Alerts.panelOpen = !Alerts.panelOpen }
    }
    IpcHandler {
        // STRATA, the day journal (services/Journal.qml): the day shown and what was kept; for the tests and for scripts
        target: "strata"
        function state(): string {
            return JSON.stringify({ today: Journal.today, viewDate: Journal.viewDate, view: Journal.view, entry: Journal.entry,
                                    entryLoaded: Journal.entryLoaded, known: Object.keys(Journal.known).filter(k => Journal.known[k]),
                                    totals: Journal.appTotals })
        }
        // for its window, a program of its own (vendor/strata): what is kept, where the words go, that day's events; today is
        // written down first, for it reads the file
        function about(day: string): string {
            Journal.save()
            Agenda.refreshSoon()
            return JSON.stringify({ keeping: Config.journal, songs: Config.journalMusic, nox: Config.noxInStrata, entries: Journal.entryDir,
                                    events: Agenda.on(Journal.dateOf(day || Journal.today)).map(e => ({ title: e.title, place: e.location || "", start: e.start.getTime(), end: e.end.getTime(), allDay: !!e.allDay })) })
        }
        function openDay(day: string): void { Journal.openDay(day) }      // the panel, on that day (as the bar's calendar asks)
        function showDay(day: string): void { Journal.show(day) }    // not "show": qs ipc call … show is taken by "qs ipc show"
        function setEntry(text: string): void { Journal.setEntry(text) }
        function sample(): void { Journal.sample(); Journal.save() }
        function forget(day: string, what: string): void { Journal.forget(day, what) }   // play:N, music, apps, all
        function scan(): void { Journal.scan() }
        function open(): void { Panels.setOpen("strata", true) }
        // tasks and habits (services/Duties.qml); a time at the end of the text is its reminder
        function taskAdd(text: string, day: string): string { return Duties.addTask(text, day) }
        function habitAdd(text: string): string { return Duties.addHabit(text) }
        function dutyToggle(id: string, day: string): void { Duties.toggle(id, day) }
        function dutyRemove(id: string): void { Duties.remove(id) }
        function dutyFile(id: string, path: string): void { Duties.setFile(id, path) }
        function dutyOpen(id: string): bool { return Duties.openFile(id) }
        function dutyTimer(id: string, minutes: int): bool { return Duties.startTimer(id, minutes) }
        function dutyAt(id: string, at: string): bool { if (at === "") { Duties.setAt(id, ""); return true } return Duties.setWhen(id, at) }      // its reminder: "22:40", "+5" (minutes from now), or "" for none
        function duties(day: string): string {
            const d = day || Journal.today
            return JSON.stringify({ tasks: Duties.tasksOn(d), habits: Duties.habitsOn(d).map(h => ({ id: h.id, text: h.text, at: h.at, done: !!h.checks[d], run: Duties.run(h, d) })),
                                    open: Duties.openCount(d), lastReminder: Duties.lastReminder, ready: Duties.ready, keeper: Duties.keeper })
        }
        function remind(): void { Duties.remind() }
    }
    IpcHandler {
        // LOCKET, the passwords and the keys (services/Locket.qml): what is known, never a secret, and no attribute beyond an
        // entry's label, its service and its login; copying and generating (the tests' fake keyring). The window is a program of its own: open, page
        target: "locket"
        // its files (ROADMAP 21): what a right click offers, and the same actions by name
        function fileState(): string { return JSON.stringify({ key: Locket.ownKey ? Locket.ownKey.fp : "", recipients: Locket.recipients.map(k => k.uid), note: Locket.fileNote, checked: Locket.checked }) }
        function fileMenu(path: string): string { return JSON.stringify(Locket.fileMenu(path, false, null).map(i => i.label)) }
        function file(what: string, path: string): void { Locket.files(what, [path]) }          // lock, unlock, sign, verify
        function lockFor(path: string): void { Locket.askLockFor([path]) }
        function makeKey(): void { Locket.makeKey() }
        function refreshKey(): void { Locket.refreshKey() }
        function importKey(path: string): void { Locket.importKey(path) }
        function state(): string {
            return JSON.stringify({ service: Locket.service, loading: Locket.loading, status: Locket.status, holding: Locket.holding,
                                    asking: Locket.asking, held: Locket.heldLabel,
                                    collections: Locket.collections.map(c => ({ label: c.label, locked: c.locked })),
                                    entries: Locket.items.map(i => ({ label: i.label, service: String(i.attrs.service || i.attrs.application || ""),
                                                                      login: i.user, locked: i.locked })),
                                    ssh: Locket.ssh.map(k => ({ name: k.name, fp: k.fp, inAgent: k.inAgent, file: k.file })),
                                    gpg: Locket.gpg.map(k => ({ uid: k.uid, fp: k.fp, expires: k.expires, secret: k.secret,
                                                                subs: k.subs.map(s => ({ fp: s.fp, expires: s.expires, caps: s.caps })) })),
                                    expiring: Locket.expiring })
        }
        function refresh(): void { Locket.refresh() }
        function refreshShards(): void { Locket.refreshShards() }
        function copy(label: string): bool { const i = Locket.items.find(e => e.label === label); if (i) Locket.copy(i); return !!i }
        function copyLogin(label: string): bool { const i = Locket.items.find(e => e.label === label); if (i) Locket.copyUser(i); return !!(i && i.user) }
        function generateFor(label: string, login: string, site: string): void { Locket.generate(label, "", Locket.entryAttrs(label, login, site)) }
        function clear(): void { Locket.clearNow() }
        function lock(): void { Locket.lockAll() }
        function page(name: string): void { Locket.show(name === "shards" ? "Keys" : name === "passwords" ? "Passwords" : name) }      // a page of the program
        function open(): void { Panels.setOpen("locket", true) }
    }
    IpcHandler {
        // the shell's own lock (services/ShellLock.qml): scripts/labwc-lock.sh asks it first; false means "not this preset's
        // lock", and hyprlock locks. There is no unlock here: only the password does that.
        target: "lock"
        function now(): bool { return ShellLock.lock() }
        function state(): string { return ShellLock.state() }
    }
    IpcHandler {
        // NOX, the local agent, a program of its own (services/Nox.qml): what to hand it, and what it asks about the desktop.
        // Its own words come percent-encoded (`ipc call` parts an argument at a comma).
        target: "nox"
        function state(): string {
            return JSON.stringify({ engine: Nox.engineThere, connected: Nox.connected, busy: Nox.busy, mode: Nox.mode, model: Nox.model, workspace: Nox.workspace,
                                    to: Nox.destination, server: Nox.server, serving: Nox.serving, starting: Nox.starting, modelFile: Nox.modelFile })
        }
        // what it asks: the desktop as a page, whether an action is offered (its label, else nothing), doing one the user
        // approved there (its label, else nothing), and where ZORIAFS is (while NOX may see it) and the downloaded models
        function desktop(): string { return DesktopMd.text() }
        function allows(action: string): bool { return DesktopMd.allows(decodeURIComponent(action)) }
        function label(action: string): string { const a = decodeURIComponent(action); return DesktopMd.allows(a) ? DesktopMd.label(a) : "" }
        function tell(part: string): string { return DesktopMd.tell(decodeURIComponent(part)) }              // more about one part, read without asking
        function look(action: string): string { return DesktopMd.look(decodeURIComponent(action)) }          // the colours an action would put on
        function act(action: string): string {
            const a = decodeURIComponent(action), l = DesktopMd.allows(a) ? DesktopMd.label(a) : ""
            return l !== "" && DesktopMd.run(a) ? l : ""
        }
        function about(): string {
            const before = {}                // what this shell's settings said of it before it had its own: taken over at its first start
            for (const i of Settings.schema) if (i.group === "NOX") before[i.key] = Config[i.key]
            return JSON.stringify({ mount: Config.noxInZoriafs && ZoriaFs.mounted ? ZoriaFs.mountDir : "", models: Models.dir, before: before })
        }
        function changed(): void { Nox.look() }                                             // it wrote what it is doing (now.json)
        // the file manager's action and scripts/nox-send.sh come in here: refused when that place is switched off
        function attachFile(path: string): void { if (!Nox.refused("files")) Nox.attachPath(path) }
        function attachDir(path: string): void { if (!Nox.refused("files")) Nox.attachPath(path) }
        function verb(what: string, path: string, dir: bool): void { if (!Nox.refused("files")) Nox.verb(what, path, dir) }    // summarise, rename (nox-send.sh)
        function ask(text: string): bool { return Nox.ask(text) }                          // as the launcher's "?" does
        function strata(day: string): bool { return Nox.summariseDay(day) }                // STRATA's SUMMARISE (its window is another process)
        function aboutWindow(): bool { return Nox.aboutWindow() }
        function aboutProgram(pid: int, name: string): bool { return Nox.aboutProgram(pid, name, "") }
        function aboutView(): bool { return Nox.aboutView(Admin.pane.label || Admin.cat.label || "view", Admin.textView ? Admin.text : Admin.filtered.slice(0, 200).map(r => r.cells.join("  |  ")).join("\n")) }
        function offered(place: string): bool { return Nox.offered(place) }
        function attachText(name: string, text: string): void { Nox.attachText(name, text) }
        function mode(name: string): void { Nox.setMode(name) }
        function workspace(path: string): void { Nox.setWorkspace(path) }
        function stop(): void { Nox.stop() }
        function reset(): void { Nox.reset() }
        function journal(): string { return Nox.journalPath }
        function open(): void { Panels.setOpen("nox", true) }
    }
    IpcHandler {
        target: "debug"
        function off(part: string): string { Debug.set(part, true); return Debug.list() }
        function on(part: string): string { Debug.set(part, false); return Debug.list() }
        function list(): string { return Debug.list() }
        // what SysMon reads and how often (ROADMAP 36): live (the full read every 2 s) or only the network's counts
        function sysmon(): string { return JSON.stringify({ live: SysMon.live, netWatch: SysMon.netWatch, rx: SysMon.rxRate, tx: SysMon.txRate, cpu: SysMon.cpu, netReads: SysMon.netReads }) }
    }
    // what the Settings application sends: changes, and actions the shell does for it (services/Settings.qml, ROADMAP 7.3)
    IpcHandler {
        target: "settings"
        function apply(changes: string): void { Settings.applyFromApp(changes) }
        function invoke(name: string, args: string): bool { return Settings.callFromApp(name, args) }
    }
    IpcHandler {
        target: "panel"
        // qs -c zoria ipc call panel toggle timer|notes|net|dl|sched
        function toggle(name: string): void { Panels.toggle(name) }
        function domain(name: string): void { Settings.openDomain(name.replace(/_/g, " ")) }      // open the settings on one page: PARTS, MY CHANGES, ...
        function page(): string { return Settings.shownPage }
        function shown(name: string): void { Settings.shownPage = name }                          // the Settings application says (app.qml)
        function open(name: string): void { Panels.setOpen(name, true) }
        function bring(name: string): void { Panels.bring(name) }                                  // what a launcher does: open, or forward
        function isOpen(name: string): bool { return Panels.isOpen(name) }
        function close(name: string): void { Panels.setOpen(name, false) }
        function minimize(name: string): void { Panels.minimize(name) }
        // what Settings → Apps → Panels does (an argument with a comma is split by `qs ipc`, so lists are not passed whole)
        function off(name: string, isOff: bool): void { Panels.setOff(Panels.resolve(name), isOff) }
        function move(name: string, delta: int): void { Panels.move(Panels.resolve(name), delta) }
        function tray(name: string, on: bool): void { Panels.setTray(Panels.resolve(name), on) }
        function quit(name: string): void { const k = Panels.resolve(name); Panels.setOpen(k, false); Panels.hostQuit(k) }      // out of the tray too
        function list(): string { return JSON.stringify({ shown: Panels.list.map(p => p.key), off: Config.panelsOff, tray: Config.panelsTray, background: Object.keys(Panels.background) }) }
        function state(name: string): string {
            const key = Panels.resolve(name)
            const window = ToplevelManager.toplevels.values.find(w => w.title === Panels.label(key) + "\u200b")
            return JSON.stringify({open: Panels.isOpen(key), minimized: !!Panels.minimized[key], nativeMinimized: window ? window.minimized : null})
        }
    }
    IpcHandler {
        target: "hosted"
        // a hosted application's click on a service the shell holds: HOURGLASS, SONAR, RAVEN (services/HostedMirror.qml)
        function invoke(key: string, fn: string, args: string): bool { return Panels.fromApp(key, fn, args) }
    }
    IpcHandler {
        target: "timer"
        // qs -c zoria ipc call timer start 25m
        function start(duration: string): void { Timers.addText(duration, "") }
        function stopwatch(): void { Timers.swToggle() }
        function list(): string { return JSON.stringify(Timers.timers.map(t => ({ label: t.label, duration: t.duration, done: t.done }))) }
    }
    IpcHandler {
        target: "shottext"
        function list(): string { return JSON.stringify(ShotText.texts) }
    }
    IpcHandler {
        target: "jobs"
        function list(): string { return JSON.stringify(Jobs.all.map(j => ({ id: j.id, outside: !!j.outside, kind: j.kind || "command", name: j.label || j.cmd, project: j.project || "", running: j.running, selected: j === Jobs.current, lines: j.lines.length, last: j.lines.length ? j.lines[j.lines.length - 1] : "" }))) }
    }
    IpcHandler {
        target: "cables"
        function list(): string { return JSON.stringify({ from: Cables.from, to: Cables.to, cables: Cables.cables, problem: Cables.problem, last: Cables.last }) }
        function plug(fromId: string, toId: string): string { return Cables.plug(fromId, toId) }
        function unplug(id: string): void { Cables.unplug(id) }
        function pause(id: string, off: bool): void { Cables.pause(id, off) }
        function test(id: string): void { Cables.test(id) }
    }
    IpcHandler {
        target: "download"
        // A handoff from INDEX fills the form without creating a queue entry.
        function prepare(url: string): string {
            if (url.length > 8192 || !/^https?:\/\/[^\s/?#]+(?:[/?#]\S*)?$/i.test(url)) return "invalid"
            Downloads.prepare(url)
            return "ready"
        }
        function add(url: string): void { Downloads.add(url, "auto") }
        // a download DRAGNET runs itself, listed in SIPHON: key "dragnet:N", pct 0..1, status running|done|failed|cancelled
        function report(key: string, title: string, url: string, pct: real, size: string, status: string, file: string): void {
            Downloads.report(key, title, url, pct, size, status, file)
        }
        function list(): string { return JSON.stringify(Downloads.jobs.map(j => ({ title: j.title, url: j.url, status: j.status, pct: j.pct, tool: j.tool, file: j.file }))) }
    }

    // lock screen support (no-op unless ~/.config/zoria-extras/install-lockscreen.sh ran)
    Process {
        running: true
        command: Compositor.nativeSession ? ["true"] : ["sh", Quickshell.shellPath("scripts/lockinfo.sh")]
    }

    IpcHandler {
        target: "game"
        function toggle(): void { Game.toggle() }
        function on(): void { Game.setActive(true) }
        function off(): void { Game.setActive(false) }
        function state(): string { return Game.active ? "on" : "off" }
    }
    // CART, the couch screen (Open work 7.5): pivot takes a name or a number; key takes a pad word
    // (up down left right accept back next prev x y home leave)
    IpcHandler {
        target: "cart"
        function toggle(): void { Cart.toggle() }
        function open(): void { Cart.open() }
        function close(): void { Cart.close() }
        function state(): string { return Cart.stateJson() }
        function pivot(name: string): bool { return Cart.setPivot(/^[0-9]+$/.test(name) ? Number(name) : name) }
        function key(word: string): void { Cart.send(word) }
        function focus(key: string): void { Cart.focusKey = key }
    }
    IpcHandler {
        target: "cinema"
        function toggle(): void { Cinema.toggle() }
        function on(): void { Cinema.setActive(true) }
        function off(): void { Cinema.setActive(false) }
        function state(): string { return Cinema.active ? "on" : "off" }
    }

    IpcHandler {
        target: "launcher"
        function toggle(): void { Ui.toggleLauncher() }
        function rows(): string { return JSON.stringify(launcherLoader.item ? launcherLoader.item.results.map(r => [r.kind, r.name]) : []) }      // what is listed, for tests
        function known(): string {                                             // the applications it has, and how often it made its list, for tests
            const l = launcherLoader.item
            return JSON.stringify(l ? { made: l.appsMade, names: l.apps.map(a => a.name) } : {})
        }
        function acts(): string {                                              // the menus' own actions among them, for tests
            const lg = launcherLoader.item && launcherLoader.item.lgFace
            return JSON.stringify(lg ? lg.combinedSearchResults.filter(r => r.isMenuAction).map(r => r.menuItem.label) : [])
        }
        function apps(on: bool): void { launcherLoader.active = true; launcherLoader.item.appsView = on }
    }
    IpcHandler {
        target: "raven"
        function offer(path: string): void { Raven.offer([path]) }             // "Send with RAVEN…": the panel asks to whom
        // the drive (services/RavenDrive.qml): its state as the panel sees it, and the phone's code made (tests)
        function driveState(): string { RavenDrive.refresh(); return JSON.stringify({ on: Config.ravenDrive, running: RavenDrive.running, summary: RavenDrive.summary, error: RavenDrive.error, qr: RavenDrive.qrReady ? RavenDrive.qrPath : "" }) }
        function drivePhone(): void { RavenDrive.makeQr() }
        function add(path: string): void { Raven.add(path) }                   // several files: add each, then sendTo once; no panel
        function sendTo(peer: string): void { const p = Raven.peers.find(x => x.id === peer || x.name === peer); if (p) Raven.sendTo(p.id) }
        function accept(id: string): void { Raven.accept(id) }
        function refuse(id: string): void { Raven.refuse(id) }
        function proceed(id: string): void { Raven.proceed(id) }
        function state(): string {
            return JSON.stringify({ on: Config.ravenOn, running: Raven.running, me: Raven.me, peers: Raven.peers, offers: Raven.offers, confirms: Raven.confirms,
                                    transfers: Raven.transfers, pending: Raven.pending, error: Raven.lastError, dir: Raven.dir })
        }
    }
    // the open menu, whichever it is, and one for a thing (services/Things.qml): scripts, tests
    IpcHandler {
        target: "menu"
        function things(text: string): void { Things.open(text, 200, 200, null, {}) }
        function items(): string { return JSON.stringify(Menus.items.map(i => i ? [i.label, i.hint || ""] : null)) }
        function choose(label: string): bool { const i = Menus.items.find(x => x && x.label === label); if (i) Menus.activate(i); return !!i }
        function dismiss(): void { Menus.close() }
    }
    IpcHandler {
        target: "quicklook"
        function open(path: string): void { QuickLook.open(path) }          // the same path again closes it
        function close(): void { QuickLook.close() }
        function turn(pages: int): void { QuickLook.turn(pages) }
        function state(): string {
            const i = QuickLook.info
            return JSON.stringify({ shown: QuickLook.shown, loading: QuickLook.loading, path: QuickLook.path, kind: QuickLook.kind, mime: i.mime || "", name: i.name || "",
                                    pages: i.pages || 0, page: i.page || 0, duration: i.duration || 0, preview: i.preview || "", text: String(i.text || "").slice(0, 200) })
        }
    }
    IpcHandler {
        target: "admin"
        // a view by its key, what it shows, and its buttons by their labels (tests; scripts)
        function view(key: string): bool { return Admin.goTo(key) }
        function state(): string {
            return JSON.stringify({ category: Admin.cat.key, view: Admin.pane.key, info: Admin.info, hint: Admin.hint, loading: Admin.loading,
                                    rows: Admin.filtered.slice(0, 60).map(r => r.cells), selected: Admin.selected ? Admin.selected.cells : [], prompt: !!Admin.prompt,
                                    rowActions: Admin.rowActions.map(a => a.label), globalActions: Admin.globalActions.map(a => a.label) })
        }
        function rowAction(row: int, label: string): bool {
            const a = Admin.rowActions.find(x => x.label === label)
            if (!a || row < 0 || row >= Admin.filtered.length) return false
            Admin.rowIndex = row
            Admin.trigger(a, true)
            return true
        }
        function globalAction(label: string): bool { const a = Admin.globalActions.find(x => x.label === label); if (!a) return false; Admin.trigger(a, false); return true }
        function answer(text: string): void { Admin.submitPrompt(text) }
        function toggle(): void { Ui.toggleAdmin() }
        function open(view: string): void { Sysadmin.open(view) }
        function close(): void { Sysadmin.close() }
        // which one opens: "program" or "panel" (tests)
        function kind(): string { return Sysadmin.there ? "program" : "panel" }
        // Compatibility endpoint for closing Admin from a terminal-oriented binding.
        function shellEscape(): void { Sysadmin.close(); AdminTerm.exitIdle() }
    }
    IpcHandler {
        target: "theme"
        // qs -c zoria ipc call theme set nord | next | wallpaper
        function set(name: string): void { Themes.apply(name) }
        function next(): void { Themes.next(1) }
        function wallpaper(): void { Themes.fromWallpaper() }
        function kde(file: string, name: string): void { Themes.fromKdeScheme(file, name) }      // one KDE colour scheme as the palette
        function push(): void { Themes.push() }
        function current(): string { return Themes.current === "" ? "custom" : Themes.current }
    }
    IpcHandler {
        target: "wall"
        function random(): void { Wallpaper.random() }
        function set(path: string): void { Wallpaper.set(path) }
        function current(): string { return Wallpaper.current }
        // SCRIM (scripts/scrim-set.sh): a picture or a living one's folder, its commas in disguise
        function put(kind: string, path: string, colours: bool): bool {
            let p
            try { p = decodeURIComponent(path) } catch (e) { return false }
            if (kind === "scene") Wallpaper.setScene(p); else Wallpaper.set(p)
            if (colours) Themes.fromWallpaper(kind === "scene" ? p + "/still.png" : p)
            return true
        }
        function now(): string { return Wallpaper.scene !== "" ? Wallpaper.scene : Wallpaper.shown }
        function living(): string { return JSON.stringify({ wanted: Scenes.wanted, up: Scenes.up, rests: Scenes.rests, trouble: Scenes.trouble, fell: Scenes.fell }) }      // for the tests
    }
    IpcHandler {
        target: "keys"
        function toggle(): void { Ui.toggleHelp() }
    }
    IpcHandler {
        target: "welcome"
        function open(): void { Ui.openWelcome() }
        function close(): void { Ui.welcome = false }
        function finish(): void { Ui.finishWelcome() }
        function step(n: int): void { Ui.welcomeStep = n }
        function done(): bool { return Config.welcomeDone }
        function page(): int { return Ui.welcome ? Ui.welcomePage : -1 }
    }
    IpcHandler {
        target: "control"
        function toggle(): void { Ui.toggleSidebar() }
        function pane(n: int): void { Ui.prefsPane = n }
    }
    IpcHandler {
        target: "clipboard"
        function toggle(): void { if (Ui.launcher) Ui.launcher = false; else Ui.openClipboard() }
    }
    IpcHandler {
        target: "screenshot"
        // bin/zoria-helper asks what to take: services/ShotPick.qml
        function pick(token: string, mode: string, who: string): string { return ShotPick.begin(token, mode, who) }
        function dropPick(token: string): void { ShotPick.drop(token) }
        function pickState(): string { return JSON.stringify({ active: ShotPick.active, mode: ShotPick.mode, who: ShotPick.who, windows: Scan.windows.length }) }
        function region(): void { Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/screenshot.sh"), "region", Config.screenshotDir, "0"]) }
        function regionClip(): void { Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/screenshot.sh"), "region-clip", Config.screenshotDir, "0"]) }
        function full(): void { Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/screenshot.sh"), "full", Config.screenshotDir, "0"]) }
    }
    IpcHandler {
        target: "record"
        // qs -c zoria ipc call record start region|screen|window
        function start(mode: string): void { Rec.start(mode) }
        function stop(): void { Rec.stop() }
        function toggle(mode: string): void { Rec.toggle(mode) }
        function gif(spec: string): void { Rec.gifCommand(spec) }
        function state(): string { return Rec.active ? "recording " + Rec.elapsed + "s" : Rec.asking !== "" ? "choosing" : "idle (" + Rec.backend + ")" }
    }
    IpcHandler {
        target: "night"
        function toggle(): void { Display.toggleNight() }
    }
    IpcHandler {
        target: "bar"
        // qs -p <ZORIA> ipc call bar popup calendar|net|bt|audio|battery|shot|panels (tests: a popup without a click)
        function popup(name: string): void { Ui.togglePopup(name, Quickshell.screens[0]) }
        function current(): string { return Ui.popup }
        // where a popup's anchor is inside its bar (calendar, net, bt, audio, battery, shot, panels; the tests click there)
        function anchor(name: string): string { return JSON.stringify(Ui.anchorOf(name)) }
    }
    IpcHandler {
        // what of the shell's own is up, and all of it put away (the tests: a sweep that must know where it stands)
        target: "overlays"
        function state(): string { return JSON.stringify({ launcher: Ui.launcher, control: Ui.sidebar, popup: Ui.popup, menu: Ui.menu }) }
        function close(): void { Ui.closeOverlays(); Ui.closeSidebar() }
    }
    IpcHandler {
        target: "media"
        function toggle(): void { Panels.toggle("media") }
        function popup(): void { Ui.toggleMedia() }
        // the song clock the shell shows, in seconds, and how many times the song has started afresh (for the tests)
        function clock(): string { return JSON.stringify({ pos: Media.pos, length: Media.len, plays: Media.playGeneration }) }
        function seek(fraction: string): void { Media.seekTo(Number(fraction)) }
        // what the shell sees of the players (for the tests): each by its name on the bus, and the one it shows
        function state(): string { return JSON.stringify({ players: Media.players.map(p => ({ bus: String(p.dbusName || ""), identity: String(p.identity || ""), playing: !!p.isPlaying, title: String(p.trackTitle || "") })), active: Media.active ? String(Media.active.dbusName || "") : "", playing: Media.playing, label: Media.label, art: Media.art, file: Media.localFile, visualiser: Cava.active }) }
    }
    IpcHandler {
        // zoriafs (services/ZoriaFs.qml): FUSE3 mountpoint, status and last plumbed object
        target: "zoriafs"
        function state(): string { return JSON.stringify({ enabled: ZoriaFs.enabled, mounted: ZoriaFs.mounted, mount: ZoriaFs.mountDir, error: ZoriaFs.lastError, lastPlumb: ZoriaFs.lastPlumb }) }
        function mount(): void { ZoriaFs.startDaemon() }
        function sync(): void { ZoriaFs.pushState() }
    }
}
