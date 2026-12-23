// LookingGlassLauncher.qml — keyboard-driven hierarchical command menu
// dressed in WONDERLAND / TEA PARTY / RED COURT surrealist aesthetic:
//   - Instant drill-down action tree: Apps, Learn, Trigger, Style, Setup, Install, System
//   - ↑ / ↓ navigate, Enter / → drills in or runs, ← / Backspace (empty query) / Esc steps back up
//   - Typing immediately filters both menu actions and desktop search results (apps, windows, math, commands, files)
//   - One narrow column: the field, then the list; no side pane, no chips (the user, 2026-12-09)
// The launcher style "descent" is the same tree in GHOST's dress (trace, the user 2026-12-22: "closer to Omarchy's menu"):
// the row under the bar is inverted, a switch says its state, and Launcher.qml draws an outline for every level gone into.
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components
import "keep.js" as Keep

Item {
    id: root
    required property var launcher

    property bool trace: false
    property var pathStack: []
    property var cameFrom: []                       // the row left at each level: going back returns to it
    property int menuIndex: 0

    readonly property bool searching: launcher.query.trim() !== ""
    readonly property string currentNode: pathStack.length > 0 ? pathStack[pathStack.length - 1] : "root"

    readonly property int rowH: trace ? Theme.px(34) : Math.max(Theme.px(36), Theme.fontNormal + Theme.px(16))
    readonly property real listNeed: Math.max(1, Math.min(12, activeList.length)) * (rowH + 1)     // the list's height, twelve rows at most
    readonly property var trail: pathStack.map(n => nodeTitle(n))

    function resetMenu() {
        pathStack = []
        cameFrom = []
        menuIndex = 0
    }

    onVisibleChanged: if (visible) resetMenu()
    onCurrentNodeChanged: menuIndex = 0

    function pushNode(nodeId) {
        cameFrom = cameFrom.concat([menuIndex])
        pathStack = pathStack.concat([nodeId])
        menuIndex = 0
    }

    function popNode() {
        if (pathStack.length === 0) return false
        const row = cameFrom[cameFrom.length - 1] || 0
        cameFrom = cameFrom.slice(0, -1)
        pathStack = pathStack.slice(0, -1)
        menuIndex = row
        return true
    }

    function handleEscape() {
        if (searching) {
            launcher.write("")
            return true
        }
        return popNode()
    }

    function pinKeyFor(entry) {
        if (!entry || !entry.id) return ""
        const raw = String(entry.id), bare = raw.replace(/\.desktop$/, "")
        if (Pins.has(raw)) return raw
        if (Pins.has(bare)) return bare
        return raw
    }
    function isPinned(entry) {
        if (!entry || !entry.id) return false
        const raw = String(entry.id), bare = raw.replace(/\.desktop$/, "")
        return Pins.has(raw) || Pins.has(bare)
    }
    function openWindowsFor(entry) {
        if (!entry || !entry.id) return []
        const bare = String(entry.id).replace(/\.desktop$/, "").toLowerCase()
        const tail = bare.split(".").pop()
        return (Windows.windows || []).filter(w => {
            const c = String(w.cls || "").toLowerCase()
            return c === bare || c === tail || c.split(".").pop() === tail
        })
    }

    function nodeTitle(id) {
        if (id === "apps") return "Apps"
        if (id === "apps:categories") return "Categories"
        if (id.indexOf("cat:") === 0) return Theme.say(id.slice(4))
        if (id === "learn") return "Learn"
        if (id === "trigger") return "Trigger"
        if (id === "capture") return "Capture"
        if (id === "record") return "Screen Record"
        if (id === "toggle") return "Toggles"
        if (id === "style") return "Style"
        if (id === "style:family") return "Surreal Family"
        if (id === "style:presets") return "All Presets"
        if (id === "style:launcher") return "Launcher Style"
        if (id === "style:icons") return "Icon Style"
        if (id === "setup") return "Setup"
        if (id === "panels") return "Panels"
        if (id === "install") return "Install & Packages"
        if (id === "system") return "System"
        return "Menu"
    }

    // Hierarchical menu nodes
    function itemsForNode(node) {
        if (node === "root") {
            return [
                { kind: "sub", target: "apps", glyph: Theme.gApps, label: "Apps", badge: launcher.apps.length + " installed", desc: "Launch applications, browse favourites or categories." },
                { kind: "sub", target: "learn", glyph: "󰌌", label: "Learn", badge: "keys & docs", desc: "Keybindings cheat sheet, welcome tour, system overview and NOX assistant." },
                { kind: "sub", target: "trigger", glyph: "󰄀", label: "Trigger", badge: "capture & modes", desc: "Screenshots, screen recording, clipboard, night light, desktop snow and toggles." },
                { kind: "sub", target: "style", glyph: "󰏘", label: "Style", badge: Config.presetName || "custom", desc: "Switch presets, wallpapers, palettes, icon styles and interface scale." },
                { kind: "sub", target: "setup", glyph: "󰒓", label: "Setup", badge: "hardware & shell", desc: "Audio, network, Bluetooth, displays, input, panels and security." },
                { kind: "sub", target: "install", glyph: "󰏖", label: "Install", badge: "packages & AI", desc: "Manage system packages, containers, VMs and local AI models." },
                { kind: "sub", target: "system", glyph: Theme.gPower, label: "System", badge: "session", desc: "Lock screen, control salon, reload shell, suspend, log out, restart or shut down." }
            ]
        }
        if (node === "apps") {
            const out = [
                { kind: "sub", target: "apps:categories", glyph: "󰉋", label: "Browse by Category", badge: launcher.categoryGroups.length + " groups", desc: "Explore applications grouped by desktop category." }
            ]
            const favs = launcher.pinnedApps
            for (const f of favs) {
                out.push({ kind: "app", entry: f, label: f.name, badge: "pinned", desc: f.comment || f.genericName || "Pinned application" })
            }
            const favIds = {}
            for (const f of favs) favIds[f.id] = true
            for (const a of launcher.apps) {
                if (favIds[a.id]) continue
                out.push({ kind: "app", entry: a, label: a.name, badge: launcher.categoryFor(a).toLowerCase(), desc: a.comment || a.genericName || "Installed application" })
            }
            return out
        }
        if (node === "apps:categories") {
            return launcher.categoryGroups.map(c => ({
                kind: "sub",
                target: "cat:" + c.label,
                glyph: launcher.categoryGlyph(c.label),
                label: Theme.say(c.label),
                badge: String(c.count),
                desc: c.count + " applications in " + Theme.say(c.label)
            }))
        }
        if (node.indexOf("cat:") === 0) {
            const cat = node.slice(4)
            return launcher.apps
                .filter(a => launcher.categoryFor(a) === cat)
                .map(a => ({ kind: "app", entry: a, label: a.name, badge: "", desc: a.comment || a.genericName || cat }))
        }
        if (node === "learn") {
            return [
                { kind: "act", glyph: "󰌌", label: "Keybindings Cheat Sheet", badge: "Super+?", desc: "Inspect all active keyboard shortcuts for this session.", run: () => { Ui.launcher = false; Ui.toggleHelp() } },
                { kind: "act", glyph: "󰋼", label: "Welcome & Session Tour", badge: "guide", desc: "Open the interactive desktop tour and dependency check.", run: () => { Ui.launcher = false; Ui.openWelcome() } },
                { kind: "act", glyph: "󰚩", label: "Ask NOX (Local Agent)", badge: "? query", desc: "Switch prompt to NOX local AI assistant.", keepOpen: true, run: () => { launcher.inputField.text = "?"; launcher.inputField.cursorPosition = 1 } },
                { kind: "act", glyph: "󰆍", label: "Shell Command Palette", badge: "> cmd", desc: "Browse built-in desktop and shell commands.", keepOpen: true, run: () => { launcher.inputField.text = ">"; launcher.inputField.cursorPosition = 1 } },
                { kind: "act", glyph: "󰈙", label: "STRATA Day Journal", badge: "journal", desc: "Review what ran, what played and your daily notes.", run: () => { Ui.launcher = false; Panels.setOpen("strata", true) } }
            ]
        }
        if (node === "trigger") {
            return [
                { kind: "sub", target: "capture", glyph: "󰄀", label: "Capture Screenshot", badge: "grim / slurp", desc: "Capture region or full screen to file or clipboard." },
                { kind: "sub", target: "record", glyph: "󰑊", label: Rec.active ? "Stop Recording (" + Rec.elapsed + "s)" : "Screen Record", badge: Rec.active ? "recording" : "video", desc: "Start or stop screen or region video capture." },
                { kind: "sub", target: "toggle", glyph: "󰔡", label: "Quick Toggles", badge: "modes", desc: "Toggle Night Light, Do Not Disturb, Game Mode, Cinema Mode, Awake Lock." },
                { kind: "act", glyph: "󰅍", label: "Clipboard History", badge: "; clip", desc: "Search and paste recent clipboard items.", keepOpen: true, run: () => { launcher.inputField.text = ";"; launcher.inputField.cursorPosition = 1 } },
                { kind: "act", glyph: "󰌆", label: "LOCKET Passwords & Keys", badge: "* vault", desc: "Search keyring entries; the vault and the keys are in the LOCKET panel.", keepOpen: true, run: () => { launcher.inputField.text = "*"; launcher.inputField.cursorPosition = 1 } },
                { kind: "act", glyph: "󰉋", label: "Open File Manager", badge: Config.fileManager, desc: "Browse your home folder in the configured file manager.", run: () => { Ui.launcher = false; Icons.openFolder(Quickshell.env("HOME") || "~") } },
                { kind: "act", glyph: "󰖯", label: "Window Scanner", badge: "inspect", desc: "Inspect live window geometry, PIDs and CPU usage.", run: () => { Ui.launcher = false; Ui.toggleScanner() } }
            ]
        }
        if (node === "capture") {
            return [
                { kind: "act", glyph: "󰆞", label: "Region to File", badge: "PNG", desc: "Select a region and save PNG with preview notification.", run: () => { Ui.launcher = false; Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/screenshot.sh"), "region", Config.screenshotDir, "0"]) } },
                { kind: "act", glyph: "󰅍", label: "Region to Clipboard", badge: "wl-copy", desc: "Select a region and copy directly to the clipboard.", run: () => { Ui.launcher = false; Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/screenshot.sh"), "region-clip", Config.screenshotDir, "0"]) } },
                { kind: "act", glyph: "󰍹", label: "Full Screen to File", badge: "PNG", desc: "Capture the entire output and save PNG.", run: () => { Ui.launcher = false; Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/screenshot.sh"), "full", Config.screenshotDir, "0"]) } },
                { kind: "act", glyph: "󰔛", label: "Full Screen in 3 Seconds", badge: "3s delay", desc: "Capture full screen after a 3-second countdown.", run: () => { Ui.launcher = false; Quickshell.execDetached(["sh", Quickshell.shellPath("scripts/screenshot.sh"), "full", Config.screenshotDir, "3"]) } }
            ]
        }
        if (node === "record") {
            if (Rec.active) {
                return [
                    { kind: "act", glyph: "󰓛", label: "Stop Current Recording", badge: Rec.elapsed + "s", desc: "Finish recording and save video file.", run: () => { Ui.launcher = false; Rec.stop() } }
                ]
            }
            return [
                { kind: "act", glyph: "󰆞", label: "Record Selected Region", badge: "region", desc: "Select an area of the screen to record.", run: () => { Ui.launcher = false; Rec.start("region") } },
                { kind: "act", glyph: "󰍹", label: "Record Full Screen", badge: "screen", desc: "Record the entire screen.", run: () => { Ui.launcher = false; Rec.start("screen") } }
            ]
        }
        if (node === "toggle") {
            return [
                { kind: "act", glyph: "󰖔", label: "Night Light", badge: Display.night ? "ON" : "OFF", desc: "Warm display colour temperature.", keepOpen: true, run: () => Display.toggleNight() },
                { kind: "act", glyph: "󰂛", label: "Do Not Disturb", badge: Notifs.dnd ? "ON" : "OFF", desc: "Silence incoming notification popups.", keepOpen: true, run: () => { Notifs.dnd = !Notifs.dnd } },
                { kind: "act", glyph: "󰅶", label: "Stay Awake Lock", badge: SleepLock.active ? "ON" : "OFF", desc: "Prevent idle suspend and screen blanking.", keepOpen: true, run: () => SleepLock.toggle() },
                { kind: "act", glyph: "󰊴", label: "Game Mode", badge: Game.active ? "ON" : "OFF", desc: "Suspend heavy background effects for low latency.", keepOpen: true, run: () => Game.toggle() },
                { kind: "act", glyph: "󰿎", label: "Cinema Mode", badge: Cinema.active ? "ON" : "OFF", desc: "Dim chrome for distraction-free viewing.", keepOpen: true, run: () => Cinema.toggle() }
            ]
        }
        if (node === "style") {
            return [
                ...(trace ? [] : [{ kind: "sub", target: "style:family", glyph: "\u2666", label: "Wonderland Family", badge: "3 variants", desc: "Switch immediately between WONDERLAND, TEA PARTY and RED COURT." }]),
                { kind: "sub", target: "style:presets", glyph: "󰏘", label: "All Desktop Presets", badge: Settings.presets.length + " presets", desc: "Transform the entire shell look, bar, frames and palette." },
                { kind: "act", glyph: "󰸉", label: "Next Random Wallpaper", badge: "shuffle", desc: "Pick a random wallpaper from your wallpaper folder.", run: () => { Ui.launcher = false; Wallpaper.random() } },
                { kind: "act", glyph: "󰔎", label: "Palette from Wallpaper", badge: "extract", desc: "Generate live shell & terminal colours from the current wallpaper.", run: () => { Ui.launcher = false; Themes.fromWallpaper() } },
                { kind: "act", glyph: "󰓡", label: "Cycle Colour Pack", badge: Themes.current || "preset", desc: "Step to the next built-in colour pack.", keepOpen: true, run: () => Themes.next(1) },
                { kind: "sub", target: "style:launcher", glyph: trace ? "󰕮" : "🚀", label: "Launcher Layout", badge: Config.launcherStyle, desc: "Try Wonderland, Command Center, Atelier, Palette or the start menu." },
                { kind: "sub", target: "style:icons", glyph: "󰀻", label: "Icon Rendering", badge: Config.iconStyle, desc: "Switch between Theme, Mono, Native tiles or Grayscale icons." },
                { kind: "act", glyph: "󰒓", label: "Open Appearance Settings", badge: "LOOK", desc: "Fine-tune UI scale, frame scale, fonts, borders and motion.", run: () => { Ui.launcher = false; Settings.openDomain("LOOK"); Panels.setOpen("cfg", true) } }
            ]
        }
        if (node === "style:family") {
            return ["WONDERLAND", "TEA PARTY", "RED COURT"].map(name => {
                const p = Settings.presetByName(name)
                return {
                    kind: "act",
                    glyph: name === "RED COURT" ? "\u2665" : name === "TEA PARTY" ? "\u2663" : "\u2666",
                    label: name,
                    badge: Config.presetName === name ? "active" : "apply",
                    desc: p ? p.about : name,
                    run: () => { Ui.launcher = false; if (p) Settings.applyPreset(p) }
                }
            })
        }
        if (node === "style:presets") {
            return (Settings.presets || []).filter(p => Settings.offeredHere(p)).map(p => ({
                kind: "act",
                glyph: Config.presetName === p.name ? "󰄬" : "󰏘",
                label: p.name,
                badge: Config.presetName === p.name ? "active" : (p.group || ""),
                desc: p.about || p.name,
                run: () => { Ui.launcher = false; Settings.applyPreset(p) }
            }))
        }
        if (node === "style:launcher") {
            return ["descent", "looking-glass", "deck", "palette", "menu", "grid", "columns", "two-pane"].map(st => ({
                kind: "act",
                glyph: Config.launcherStyle === st ? "󰄬" : "󰕮",
                label: st,
                badge: Config.launcherStyle === st ? "active" : "",
                desc: "Switch config.launcherStyle to " + st,
                keepOpen: true,
                run: () => { Settings.setConfig("launcherStyle", st) }
            }))
        }
        if (node === "style:icons") {
            return ["theme", "mono", "native", "gray"].map(ic => ({
                kind: "act",
                glyph: Config.iconStyle === ic ? "󰄬" : "󰀻",
                label: ic,
                badge: Config.iconStyle === ic ? "active" : "",
                desc: "Render application icons in " + ic + " style.",
                keepOpen: true,
                run: () => { Settings.setConfig("iconStyle", ic) }
            }))
        }
        if (node === "setup") {
            return [
                { kind: "sub", target: "panels", glyph: "󰕮", label: "Desktop Panels", badge: (Panels.list || []).length + " panels", desc: "Open TAPEDECK, SCRIBE, HOURGLASS, NOX, LOCKET, RAVEN, FATHOM and more." },
                { kind: "act", glyph: "󰕾", label: "Audio & Mixer", badge: Math.round(Audio.volume * 100) + "%", desc: "Configure output speakers, input microphones and per-app streams.", run: () => { Ui.launcher = false; Settings.openDomain("SOUND"); Panels.setOpen("cfg", true) } },
                { kind: "act", glyph: "󰤨", label: "Network & Wi-Fi", badge: Net.online ? "online" : "offline", desc: "Connect to Wi-Fi networks, VPNs and inspect interfaces.", run: () => { Ui.launcher = false; Settings.openDomain("NETWORK"); Panels.setOpen("cfg", true) } },
                { kind: "act", glyph: "󰂯", label: "Bluetooth Devices", badge: Bt.enabled ? "on" : "off", desc: "Pair and connect wireless headphones, keyboards and controllers.", run: () => { Ui.launcher = false; Settings.openDomain("BLUETOOTH"); Panels.setOpen("cfg", true) } },
                { kind: "act", glyph: "󰍹", label: "Displays & Scale", badge: Quickshell.screens.length + " screen(s)", desc: "Adjust monitor resolution, fractional scale and night temperature.", run: () => { Ui.launcher = false; Settings.openDomain("DISPLAYS"); Panels.setOpen("cfg", true) } },
                { kind: "act", glyph: "󰌌", label: "Keyboard, Mouse & Touchpad", badge: Kbd.current || "input", desc: "Configure pointer speed, flat acceleration, natural scroll and gestures.", run: () => { Ui.launcher = false; Settings.openDomain("INPUT"); Panels.setOpen("cfg", true) } },
                { kind: "act", glyph: "󰒓", label: "All Settings (TUNER)", badge: "settings", desc: "Open the complete desktop settings window.", run: () => { Ui.launcher = false; Panels.setOpen("cfg", true) } }
            ]
        }
        if (node === "panels") {
            return (Panels.list || []).map(p => ({
                kind: "act",
                glyph: Theme.g(p.glyph),
                label: p.label || p.key.toUpperCase(),
                badge: Panels.isOpen(p.key) ? "open" : "",
                desc: p.desc || "",
                run: () => { Ui.launcher = false; Panels.bring(p.key) }
            }))
        }
        if (node === "install") {
            return [
                { kind: "act", glyph: "󰏖", label: "Packages & Updates (SYSADMIN)", badge: "pacman", desc: "Inspect installed packages, updates and system services.", run: () => { Ui.launcher = false; Ui.admin = true; Admin.goTo("packages") } },
                { kind: "act", glyph: "󰚩", label: "Local AI Models (GGUF / llama)", badge: "COMPUTE", desc: "Download, configure and start local GGUF models for NOX.", run: () => { Ui.launcher = false; Ui.admin = true; Admin.goTo("aimodels") } },
                { kind: "act", glyph: "󰡨", label: "Containers & Virtual Machines", badge: "COMPUTE", desc: "Manage Podman/Docker containers and libvirt VMs.", run: () => { Ui.launcher = false; Ui.admin = true; Admin.goTo("containers") } },
                { kind: "act", glyph: "󰒋", label: "System Services (systemd)", badge: "units", desc: "Start, stop and inspect user & system units and logs.", run: () => { Ui.launcher = false; Ui.admin = true; Admin.goTo("units") } }
            ]
        }
        if (node === "system") {
            return [
                { kind: "act", glyph: "󰕮", label: trace ? "Open CONTROL" : "Open Control Salon", badge: "sidebar", desc: trace ? "The control centre at the side." : "Open the Control Salon at the side.", run: () => { Ui.launcher = false; Ui.sidebar = true } },
                { kind: "act", glyph: Theme.gLock, label: "Lock Screen", badge: "hyprlock", desc: "Lock the current desktop session immediately.", run: () => { Ui.launcher = false; Compositor.lock() } },
                { kind: "act", glyph: "󰑓", label: "Reload Desktop Shell", badge: "quickshell", desc: "Hot-reload the shell configuration without closing apps.", run: () => { Ui.launcher = false; ShellLock.reload(true) } },
                { kind: "act", glyph: Theme.gSleep, label: "Suspend", badge: "sleep", exact: true, desc: "Put the computer to sleep.", run: () => { Ui.launcher = false; Quickshell.execDetached(["systemctl", "suspend"]) } },
                { kind: "act", glyph: Theme.gLogout, label: "Log Out", badge: "end session", danger: true, desc: "Close the desktop session and return to the login greeter.", run: () => { Ui.launcher = false; Compositor.logout() } },
                { kind: "act", glyph: Theme.gRestart, label: "Restart Computer", badge: "reboot", danger: true, desc: "Reboot the machine.", run: () => { Ui.launcher = false; Quickshell.execDetached(["systemctl", "reboot"]) } },
                { kind: "act", glyph: Theme.gPower, label: "Shut Down", badge: "poweroff", danger: true, desc: "Power off the machine.", run: () => { Ui.launcher = false; Quickshell.execDetached(["systemctl", "poweroff"]) } }
            ]
        }
        return []
    }

    // Flat searchable index of the menu actions so typing "capture", "style", "tea party", "night", etc. finds them immediately!
    readonly property var searchableMenuActions: {
        const nodes = ["learn", "capture", "record", "toggle", "style", ...(trace ? [] : ["style:family"]), "setup", "install", "system"]
        const acc = []
        for (const n of nodes) {
            const groupName = nodeTitle(n)
            for (const it of itemsForNode(n)) {
                if (it.kind === "act")
                    acc.push(Object.assign({ menuGroup: groupName }, it))
            }
        }
        return acc
    }

    readonly property var combinedSearchResults: {
        if (!searching) return []
        const q = launcher.query.trim().toLowerCase()
        const matchedMenu = []
        if (launcher.folder === "" && !/^[>;:*?]/.test(q)) {
            for (const m of searchableMenuActions) {
                const hay = (m.label + " " + m.menuGroup + " " + (m.badge || "") + " " + (m.desc || "")).toLowerCase()
                // what ends the session or stops the machine answers to its whole name only, as the palette's commands do
                const named = !m.danger && !m.exact || m.label.toLowerCase() === q || (m.badge || "").toLowerCase() === q || m.label.toLowerCase().replace(/ /g, "") === q
                if (named && hay.indexOf(m.danger || m.exact ? "" : q) >= 0) {
                    matchedMenu.push({
                        isMenuAction: true,
                        menuItem: m,
                        score: m.label.toLowerCase().indexOf(q) === 0 ? 2 : 1
                    })
                }
            }
            matchedMenu.sort((a, b) => b.score - a.score)
        }
        const base = (launcher.results || []).map((r, idx) => ({ isMenuAction: false, raw: r, rawIndex: idx }))
        return matchedMenu.slice(0, 8).concat(base)
    }

    property int searchIndex: 0
    property var pointer: ({})
    property var held: ({ q: "", at: 0, list: [] })
    onCombinedSearchResultsChanged: searchIndex = Keep.place(held, launcher.query, combinedSearchResults, searchIndex, Date.now())

    readonly property var activeList: searching ? combinedSearchResults : itemsForNode(currentNode)
    onActiveListChanged: {
        if (!searching && menuIndex >= activeList.length) menuIndex = Math.max(0, activeList.length - 1)
    }

    function activateItem(idx) {
        if (searching) {
            const s = combinedSearchResults[idx]
            if (!s) return
            if (s.isMenuAction) {
                if (!s.menuItem.keepOpen) Ui.launcher = false
                s.menuItem.run()
            } else {
                launcher.accept(s.rawIndex)
            }
            return
        }
        const it = activeList[idx]
        if (!it) return
        if (it.kind === "sub") {
            pushNode(it.target)
        } else if (it.kind === "app") {
            launcher.launchApp(it.entry)
        } else if (it.kind === "act" && it.run) {
            it.run()
        }
    }

    function handle(key) {
        const n = activeList.length
        if (searching) {
            if (key === Qt.Key_Down) {
                searchIndex = Math.min(Math.max(0, n - 1), searchIndex + 1)
                return true
            }
            if (key === Qt.Key_Up) {
                searchIndex = Math.max(0, searchIndex - 1)
                return true
            }
            if (key === Qt.Key_Return || key === Qt.Key_Enter) {
                activateItem(searchIndex)
                return true
            }
            return false
        }

        if (key === Qt.Key_Down) {
            if (n > 0) menuIndex = (menuIndex + 1) % n
            return true
        }
        if (key === Qt.Key_Up) {
            if (n > 0) menuIndex = (menuIndex - 1 + n) % n
            return true
        }
        if (key === Qt.Key_Right) {
            const cur = activeList[menuIndex]
            if (cur && cur.kind === "sub") {
                pushNode(cur.target)
                return true
            }
        }
        if (key === Qt.Key_Left || (key === Qt.Key_Backspace && launcher.query === "")) {
            if (popNode()) return true
        }
        if (key === Qt.Key_Return || key === Qt.Key_Enter) {
            activateItem(menuIndex)
            return true
        }
        return false
    }

    // One narrow column, keyboard first: the search field (the launcher's own, above), then the menu. No side pane, no
    // chips, no hints: a row is a sign and a name; a submenu replaces the list and a thin line says where you are.
    ColumnLayout {
        anchors.fill: parent
        spacing: 4

        // where you are: only inside a submenu
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 10
            Layout.rightMargin: 10
            visible: !root.trace && !root.searching && root.pathStack.length > 0      // with a trace the launcher's title line says it
            spacing: 8
            Text {
                text: "\u2039"
                color: Theme.amber
                font.family: Theme.fontDisplay
                font.pixelSize: Theme.fontLarge
                font.bold: true
            }
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: root.pathStack.map(n => root.nodeTitle(n)).join("  \u203A  ")
                color: Theme.amber
                font.family: Theme.fontDisplay
                font.pixelSize: Theme.fontNormal
                font.bold: true
                elide: Text.ElideRight
            }
            TapHandler { onTapped: { root.popNode(); root.launcher.inputField.forceActiveFocus() } }
        }
        Rectangle {
            Layout.fillWidth: true
            visible: !root.trace && !root.searching && root.pathStack.length > 0
            height: 1
            color: Qt.alpha(Theme.amber, 0.25)
        }

        ListView {
            id: menuList
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            spacing: 1
            model: root.activeList
            currentIndex: root.searching ? root.searchIndex : root.menuIndex
            highlightMoveDuration: 0
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)

            delegate: Rectangle {
                id: rowItem
                required property var modelData
                required property int index
                readonly property bool sel: index === (root.searching ? root.searchIndex : root.menuIndex)

                readonly property bool isSearchMenu: root.searching && !!modelData.isMenuAction
                readonly property bool isSearchRaw: root.searching && !modelData.isMenuAction
                readonly property var itemObj: isSearchMenu ? modelData.menuItem : isSearchRaw ? modelData.raw : modelData

                readonly property bool isApp: (!root.searching && modelData.kind === "app")
                    || (isSearchRaw && itemObj && itemObj.kind === "app")
                readonly property var appEntry: isApp ? itemObj.entry : null
                readonly property bool isSub: !root.searching && modelData.kind === "sub"
                readonly property bool isDanger: !!(itemObj && itemObj.danger)
                readonly property bool solid: sel && root.trace && !Theme.tonal        // the row under the bar, inverted
                readonly property color ink: solid ? Theme.onAccent : isDanger ? Theme.critical : sel ? Theme.accentInk : Theme.fg
                // a switch, a choice in use or an open panel says so
                readonly property string stateWord: !root.trace || !itemObj || root.searching ? ""
                    : ({ ON: "on", OFF: "off", active: "in use", open: "open", recording: "recording" })[itemObj.badge] || ""

                width: ListView.view.width
                height: root.rowH
                radius: Math.min(Theme.radius, Theme.px(6))
                color: solid ? (isDanger ? Theme.critical : Theme.accent) : sel ? Qt.alpha(isDanger ? Theme.critical : Theme.accent, 0.14)
                     : rowMouse.containsMouse ? Qt.alpha(Theme.fg, 0.05) : "transparent"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    spacing: 12

                    ClipThumbnail {
                        id: clipImage
                        entry: rowItem.itemObj
                        Layout.preferredWidth: Theme.px(28)
                        Layout.preferredHeight: Theme.px(28)
                    }
                    AppIcon {
                        visible: rowItem.isApp
                        Layout.preferredWidth: Theme.px(20)
                        Layout.preferredHeight: Theme.px(20)
                        source: rowItem.appEntry ? root.launcher.iconPathFor(rowItem.appEntry.icon, rowItem.appEntry.id) : ""
                        fallbackText: rowItem.appEntry ? rowItem.appEntry.name : ""
                        letters: root.trace && Config.launcherScan && Config.iconStyle === "mono"      // as in GHOST's own list
                        ink: rowItem.solid ? Theme.onAccent : Theme.fg
                    }
                    Text {
                        visible: !rowItem.isApp && !clipImage.visible
                        Layout.preferredWidth: Theme.px(20)
                        horizontalAlignment: Text.AlignHCenter
                        textFormat: Text.PlainText
                        text: rowItem.itemObj && rowItem.itemObj.glyph ? rowItem.itemObj.glyph
                            : rowItem.isSearchRaw && rowItem.itemObj.kind === "calc" ? "="
                            : rowItem.isSearchRaw && rowItem.itemObj.kind === "palette" ? ">"
                            : rowItem.isSearchRaw && rowItem.itemObj.kind === "window" ? "󰖯"
                            : root.trace ? Theme.g(0xF0614) : "\u2666"
                        color: root.trace ? rowItem.ink : rowItem.isDanger ? Theme.critical : rowItem.sel ? Theme.accentInk : Theme.amber
                        font.family: Theme.font
                        font.pixelSize: Theme.fontNormal + 1
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        textFormat: Text.PlainText
                        elide: rowItem.isSearchRaw && ["web", "siphon"].includes(rowItem.itemObj.kind) ? Text.ElideMiddle : Text.ElideRight
                        text: rowItem.isSearchMenu ? rowItem.itemObj.label
                            : rowItem.isSearchRaw ? (rowItem.itemObj.kind === "palette" ? ">" + rowItem.itemObj.name : String(rowItem.itemObj.name || "") + (rowItem.itemObj.place ? "   · " + rowItem.itemObj.place : ""))
                            : String(rowItem.modelData.label || "")
                        color: rowItem.ink
                        font.family: Theme.font
                        font.pixelSize: Theme.fontNormal + 1
                        font.weight: rowItem.sel ? Font.DemiBold : Font.Normal
                    }

                    // where a found menu action lives; nothing else sits on the right
                    Text {
                        visible: rowItem.isSearchMenu
                        Layout.maximumWidth: rowItem.width * 0.32
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        text: rowItem.isSearchMenu ? String(rowItem.itemObj.menuGroup || "") : ""
                        color: rowItem.solid ? Theme.onAccent : Theme.fgFaint
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSmall
                    }
                    Text {
                        visible: rowItem.stateWord !== ""
                        textFormat: Text.PlainText
                        text: rowItem.stateWord
                        color: rowItem.solid ? Theme.onAccent : rowItem.stateWord === "off" ? Theme.fgFaint : Theme.fgDim
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSmall
                    }
                    Text {
                        visible: rowItem.isSub
                        text: "\u203A"
                        color: rowItem.solid ? Theme.onAccent : rowItem.sel ? Theme.accentInk : Theme.fgFaint
                        font.family: Theme.font
                        font.pixelSize: Theme.fontLarge
                    }
                }

                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    cursorShape: Qt.PointingHandCursor
                    onEntered: if (!root.searching) root.menuIndex = rowItem.index; else byPointer()
                    onPositionChanged: ev => { if (root.searching) byPointer(); root.launcher.carry.moved(rowMouse, ev) }
                    preventStealing: rowItem.isSearchRaw && rowItem.itemObj.kind === "file"
                    onPressed: ev => root.launcher.carry.pressed(rowItem.isSearchRaw ? rowItem.itemObj : null, ev)
                    function byPointer() { if (Keep.moved(root.pointer, mapToItem(null, mouseX, mouseY))) root.searchIndex = rowItem.index }
                    onClicked: ev => {
                        if (root.searching) root.searchIndex = rowItem.index
                        else root.menuIndex = rowItem.index
                        if (ev.button === Qt.RightButton) {
                            if (rowItem.isApp && rowItem.appEntry) {
                                const at = rowMouse.mapToItem(null, ev.x, ev.y)
                                Menus.open(Icons.appMenu(rowItem.appEntry, () => { Ui.launcher = false }), at.x, at.y, root.launcher.screen)
                            }
                            else if (rowItem.isSearchRaw)
                                root.launcher.thingMenu(rowItem.itemObj, rowMouse.mapToItem(null, ev.x, ev.y))
                        } else {
                            root.activateItem(rowItem.index)
                        }
                    }
                }
            }
        }
    }
}
