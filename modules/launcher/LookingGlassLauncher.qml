// LookingGlassLauncher.qml — keyboard-driven hierarchical command menu (Omarchy-inspired workflow)
// dressed in LOOKING GLASS / TEA PARTY / RED COURT surrealist aesthetic:
//   - Instant drill-down action tree: Apps, Learn, Trigger, Style, Setup, Install, System
//   - ↑ / ↓ navigate, Enter / → drills in or runs, ← / Backspace (empty query) / Esc steps back up
//   - Typing immediately filters both menu actions and desktop search results (apps, windows, math, commands, files)
//   - Right-hand Looking-Glass Curio card shows contextual details & quick actions
import QtQuick
import QtQuick.Layouts
import Quickshell
import qs.config
import qs.services
import qs.components

Item {
    id: root
    required property var launcher

    property var pathStack: []
    property int menuIndex: 0
    property int tickRev: 0

    readonly property bool searching: launcher.query.trim() !== ""
    readonly property string currentNode: pathStack.length > 0 ? pathStack[pathStack.length - 1] : "root"

    Timer {
        interval: 1000
        running: root.visible && Ui.launcher
        repeat: true
        onTriggered: { root.tickRev++; watchCanvas.requestPaint() }
    }

    function resetMenu() {
        pathStack = []
        menuIndex = 0
        watchCanvas.requestPaint()
    }

    onVisibleChanged: if (visible) resetMenu()
    onCurrentNodeChanged: menuIndex = 0

    function pushNode(nodeId) {
        pathStack = pathStack.concat([nodeId])
        menuIndex = 0
    }

    function popNode() {
        if (pathStack.length === 0) return false
        pathStack = pathStack.slice(0, -1)
        menuIndex = 0
        return true
    }

    function handleEscape() {
        if (searching) {
            launcher.inputField.text = ""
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

    // Hierarchical Omarchy-style menu nodes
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
                { kind: "act", glyph: "󰌆", label: "LOCKET Passwords & Keys", badge: "* vault", desc: "Search keyring entries or open SHARDS GPG/SSH manager.", keepOpen: true, run: () => { launcher.inputField.text = "*"; launcher.inputField.cursorPosition = 1 } },
                { kind: "act", glyph: "󰉋", label: "Open File Manager", badge: Config.fileManager, desc: "Browse your home folder in the configured file manager.", run: () => { Ui.launcher = false; Icons.openFolder(Quickshell.env("HOME") || "~") } },
                { kind: "act", glyph: "󰖯", label: "Window Scanner", badge: "inspect", desc: "Inspect live window geometry, PIDs and CPU usage.", run: () => { Ui.launcher = false; Scan.toggle() } }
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
                { kind: "sub", target: "style:family", glyph: "\u2666", label: "Wonderland Family", badge: "3 variants", desc: "Switch immediately between LOOKING GLASS, TEA PARTY and RED COURT." },
                { kind: "sub", target: "style:presets", glyph: "󰏘", label: "All Desktop Presets", badge: Settings.presets.length + " presets", desc: "Transform the entire shell look, bar, frames and palette." },
                { kind: "act", glyph: "󰸉", label: "Next Random Wallpaper", badge: "shuffle", desc: "Pick a random wallpaper from your wallpaper folder.", run: () => { Ui.launcher = false; Wallpaper.random() } },
                { kind: "act", glyph: "󰔎", label: "Palette from Wallpaper", badge: "extract", desc: "Generate live shell & terminal colours from the current wallpaper.", run: () => { Ui.launcher = false; Themes.fromWallpaper() } },
                { kind: "act", glyph: "󰓡", label: "Cycle Colour Pack", badge: Themes.current || "preset", desc: "Step to the next built-in colour pack.", keepOpen: true, run: () => Themes.next(1) },
                { kind: "sub", target: "style:launcher", glyph: "🚀", label: "Launcher Layout", badge: Config.launcherStyle, desc: "Try Looking Glass, Command Center, Atelier, Palette or Groups." },
                { kind: "sub", target: "style:icons", glyph: "󰀻", label: "Icon Rendering", badge: Config.iconStyle, desc: "Switch between Theme, Mono, Native tiles, Pixel or Grayscale icons." },
                { kind: "act", glyph: "󰒓", label: "Open Appearance Settings", badge: "LOOK", desc: "Fine-tune UI scale, frame scale, fonts, borders and motion.", run: () => { Ui.launcher = false; Settings.openDomain("LOOK"); Panels.setOpen("cfg", true) } }
            ]
        }
        if (node === "style:family") {
            return ["LOOKING GLASS", "TEA PARTY", "RED COURT"].map(name => {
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
            return ["looking-glass", "command-center", "atelier", "palette", "plasma", "program-manager"].map(st => ({
                kind: "act",
                glyph: Config.launcherStyle === st ? "󰄬" : "󰕮",
                label: st,
                badge: Config.launcherStyle === st ? "active" : "",
                desc: "Switch config.launcherStyle to " + st,
                keepOpen: true,
                run: () => { Config.launcherStyle = st; Settings.save() }
            }))
        }
        if (node === "style:icons") {
            return ["theme", "mono", "native", "pixel", "gray"].map(ic => ({
                kind: "act",
                glyph: Config.iconStyle === ic ? "󰄬" : "󰀻",
                label: ic,
                badge: Config.iconStyle === ic ? "active" : "",
                desc: "Render application icons in " + ic + " style.",
                keepOpen: true,
                run: () => { Config.iconStyle = ic; Settings.save() }
            }))
        }
        if (node === "setup") {
            return [
                { kind: "sub", target: "panels", glyph: "󰕮", label: "Desktop Panels", badge: (Panels.list || []).length + " panels", desc: "Open TAPEDECK, SCRIBE, HOURGLASS, NOX, LOCKET, RAVEN, SONAR and more." },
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
                glyph: "󰕮",
                label: p.label || p.key.toUpperCase(),
                badge: Panels.isOpen(p.key) ? "open" : "",
                desc: "Toggle the " + (p.label || p.key) + " desktop application.",
                run: () => { Ui.launcher = false; Panels.toggle(p.key) }
            }))
        }
        if (node === "install") {
            return [
                { kind: "act", glyph: "󰏖", label: "Packages & Updates (SYSADMIN)", badge: "pacman", desc: "Inspect installed packages, updates and system services.", run: () => { Ui.launcher = false; Ui.admin = true; Admin.goTo("packages") } },
                { kind: "act", glyph: "󰚩", label: "Local AI Models (GGUF / llama)", badge: "COMPUTE", desc: "Download, configure and start local GGUF models for NOX.", run: () => { Ui.launcher = false; Ui.admin = true; Admin.goTo("models") } },
                { kind: "act", glyph: "󰡨", label: "Containers & Virtual Machines", badge: "COMPUTE", desc: "Manage Podman/Docker containers and libvirt VMs.", run: () => { Ui.launcher = false; Ui.admin = true; Admin.goTo("containers") } },
                { kind: "act", glyph: "󰒋", label: "System Services (systemd)", badge: "units", desc: "Start, stop and inspect user & system units and logs.", run: () => { Ui.launcher = false; Ui.admin = true; Admin.goTo("services") } }
            ]
        }
        if (node === "system") {
            return [
                { kind: "act", glyph: "󰕮", label: "Open Control Salon", badge: "sidebar", desc: "Open the Looking-Glass Control Panel.", run: () => { Ui.launcher = false; Ui.sidebar = true } },
                { kind: "act", glyph: Theme.gLock, label: "Lock Screen", badge: "hyprlock", desc: "Lock the current desktop session immediately.", run: () => { Ui.launcher = false; Compositor.lock() } },
                { kind: "act", glyph: "󰑓", label: "Reload Desktop Shell", badge: "quickshell", desc: "Hot-reload the shell configuration without closing apps.", run: () => { Ui.launcher = false; ShellLock.reload(true) } },
                { kind: "act", glyph: Theme.gSleep, label: "Suspend", badge: "sleep", desc: "Put the computer to sleep.", run: () => { Ui.launcher = false; Quickshell.execDetached(["systemctl", "suspend"]) } },
                { kind: "act", glyph: Theme.gLogout, label: "Log Out", badge: "end session", danger: true, desc: "Close the desktop session and return to the login greeter.", run: () => { Ui.launcher = false; Compositor.logout() } },
                { kind: "act", glyph: Theme.gRestart, label: "Restart Computer", badge: "reboot", danger: true, desc: "Reboot the machine.", run: () => { Ui.launcher = false; Quickshell.execDetached(["systemctl", "reboot"]) } },
                { kind: "act", glyph: Theme.gPower, label: "Shut Down", badge: "poweroff", danger: true, desc: "Power off the machine.", run: () => { Ui.launcher = false; Quickshell.execDetached(["systemctl", "poweroff"]) } }
            ]
        }
        return []
    }

    // Flat searchable index of Omarchy-style menu actions so typing "capture", "style", "tea party", "night", etc. finds them immediately!
    readonly property var searchableMenuActions: {
        const nodes = ["learn", "capture", "record", "toggle", "style", "style:family", "setup", "install", "system"]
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
        if (!/^[>;:*?]/.test(q)) {
            for (const m of searchableMenuActions) {
                const hay = (m.label + " " + m.menuGroup + " " + (m.badge || "") + " " + (m.desc || "")).toLowerCase()
                if (hay.indexOf(q) >= 0) {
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
    onCombinedSearchResultsChanged: searchIndex = 0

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
                Sounds.play("enter")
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
                Sounds.play("enter")
                pushNode(cur.target)
                return true
            }
        }
        if (key === Qt.Key_Left || (key === Qt.Key_Backspace && launcher.query === "")) {
            if (popNode()) return true
        }
        if (key === Qt.Key_Return || key === Qt.Key_Enter) {
            Sounds.play("enter")
            activateItem(menuIndex)
            return true
        }
        return false
    }

    readonly property var inspected: {
        if (searching) {
            const s = combinedSearchResults[searchIndex]
            if (!s) return null
            if (s.isMenuAction) {
                const m = s.menuItem
                return { kind: "menu", name: m.label, subtitle: m.menuGroup + (m.badge ? " · " + m.badge : ""), comment: m.desc || "", glyph: m.glyph || "\u2666", icon: "", cls: "" }
            }
            const r = s.raw
            if (!r) return null
            if (r.kind === "app" && r.entry)
                return { kind: "app", name: r.name, subtitle: r.entry.genericName || launcher.categoryFor(r.entry), comment: r.entry.comment || "Installed application", icon: r.entry.icon, cls: r.entry.id, entry: r.entry }
            if (r.kind === "calc")
                return { kind: "calc", name: "= " + r.value, subtitle: "Calculator", comment: "Press Enter to copy this result to the clipboard.", glyph: "󰃬", icon: "", cls: "" }
            if (r.kind === "path")
                return { kind: "path", name: r.name, subtitle: r.path, comment: "Enter opens in file manager · Ctrl+Space opens Quick Look.", icon: "folder", cls: "", path: r.path.replace(/^~/, Quickshell.env("HOME") || "~") }
            if (r.kind === "window")
                return { kind: "window", name: r.name, subtitle: "Open window", comment: "Press Enter to focus this window.", icon: r.cls || "", cls: r.cls || "", winId: r.id }
            if (r.kind === "palette")
                return { kind: "palette", name: ">" + r.name, subtitle: "Command", comment: (r.entry && r.entry.desc) || "", glyph: "󰆍", icon: "", cls: "" }
            return { kind: r.kind, name: r.name || launcher.query, subtitle: r.kind.toUpperCase(), comment: "Press Enter to execute.", glyph: "\u2666", icon: "", cls: "" }
        }
        const it = activeList[menuIndex]
        if (!it) return null
        if (it.kind === "app" && it.entry)
            return { kind: "app", name: it.entry.name, subtitle: it.entry.genericName || launcher.categoryFor(it.entry), comment: it.desc || "", icon: it.entry.icon, cls: it.entry.id, entry: it.entry }
        return { kind: it.kind, name: it.label, subtitle: it.kind === "sub" ? "Submenu · " + (it.badge || "") : (it.badge || "Action"), comment: it.desc || "", glyph: it.glyph || "\u2666", icon: "", cls: "" }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: Theme.gap

        // ---------------------------------------------------- Breadcrumb & Pocket-Watch Bar
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: Theme.px(38)
            radius: Math.min(Theme.radius, Theme.px(10))
            color: Theme.bgAlt
            border.width: 1
            border.color: Qt.alpha(Theme.amber, 0.42)

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                spacing: 8

                Canvas {
                    id: watchCanvas
                    Layout.preferredWidth: Theme.px(24)
                    Layout.preferredHeight: Theme.px(24)
                    onPaint: {
                        const unusedTick = root.tickRev
                        void unusedTick
                        const ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        const cx = width / 2, cy = height / 2 + 1, r = Math.min(width, height) * 0.38
                        ctx.strokeStyle = Theme.amber
                        ctx.lineWidth = 1.3
                        ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2); ctx.stroke()
                        ctx.beginPath(); ctx.arc(cx, cy - r - 2, 1.6, 0, Math.PI * 2); ctx.stroke()
                        const now = new Date()
                        const ha = ((now.getHours() % 12) + now.getMinutes() / 60) * Math.PI / 6 - Math.PI / 2
                        const ma = now.getMinutes() * Math.PI / 30 - Math.PI / 2
                        ctx.strokeStyle = Theme.fg
                        ctx.lineWidth = 1.4
                        ctx.beginPath(); ctx.moveTo(cx, cy); ctx.lineTo(cx + Math.cos(ha) * r * 0.55, cy + Math.sin(ha) * r * 0.55); ctx.stroke()
                        ctx.strokeStyle = Theme.accent
                        ctx.lineWidth = 1.1
                        ctx.beginPath(); ctx.moveTo(cx, cy); ctx.lineTo(cx + Math.cos(ma) * r * 0.78, cy + Math.sin(ma) * r * 0.78); ctx.stroke()
                    }
                }

                // Back pill when inside a submenu
                Rectangle {
                    visible: !root.searching && root.pathStack.length > 0
                    Layout.preferredHeight: Theme.px(24)
                    Layout.preferredWidth: backTxt.implicitWidth + 14
                    radius: height / 2
                    color: backMouse.containsMouse ? Theme.bgRaised : Theme.surface
                    border.width: 1
                    border.color: Qt.alpha(Theme.amber, 0.45)
                    Text {
                        id: backTxt
                        anchors.centerIn: parent
                        text: "\u2190 Back"
                        color: Theme.amber
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSmall
                        font.bold: true
                    }
                    MouseArea {
                        id: backMouse
                        anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor
                        onClicked: { root.popNode(); root.launcher.inputField.forceActiveFocus() }
                    }
                }

                // Breadcrumb trail
                Row {
                    spacing: 6
                    Text {
                        text: root.searching ? "Search" : "Looking Glass"
                        color: root.pathStack.length === 0 && !root.searching ? Theme.amber : Theme.fgDim
                        font.family: Theme.fontDisplay
                        font.pixelSize: Theme.fontNormal
                        font.bold: root.pathStack.length === 0
                        MouseArea {
                            anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (root.searching) root.launcher.inputField.text = ""
                                root.resetMenu()
                                root.launcher.inputField.forceActiveFocus()
                            }
                        }
                    }
                    Repeater {
                        model: root.searching ? [] : root.pathStack
                        Row {
                            required property string modelData
                            required property int index
                            spacing: 6
                            Text { text: "\u203A"; color: Theme.fgFaint; font.pixelSize: Theme.fontNormal }
                            Text {
                                text: root.nodeTitle(modelData)
                                color: index === root.pathStack.length - 1 ? Theme.accent : Theme.fgDim
                                font.family: Theme.fontDisplay
                                font.pixelSize: Theme.fontNormal
                                font.bold: index === root.pathStack.length - 1
                                MouseArea {
                                    anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        root.pathStack = root.pathStack.slice(0, index + 1)
                                        root.menuIndex = 0
                                        root.launcher.inputField.forceActiveFocus()
                                    }
                                }
                            }
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                Text {
                    text: root.searching ? "\u2191\u2193 select  \u00B7  Enter run  \u00B7  Esc clear"
                        : root.pathStack.length > 0 ? "\u2190/Esc back  \u00B7  \u2192/Enter open"
                        : "\u2191\u2193 move  \u00B7  \u2192/Enter open  \u00B7  type anywhere"
                    color: Theme.fgFaint
                    font.family: Theme.font
                    font.pixelSize: Theme.fontSmall - 1
                }
            }
        }

        // ---------------------------------------------------- Main Split: Omarchy-style Menu List + Curio Preview
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: Theme.gap

            // Left: Clean, ultra-responsive command/menu list
            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: Math.min(Theme.radius, Theme.px(12))
                color: Theme.bgAlt
                border.width: 1
                border.color: Qt.alpha(Theme.amber, 0.35)

                ListView {
                    id: menuList
                    anchors.fill: parent
                    anchors.margins: 6
                    clip: true
                    spacing: 4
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

                        width: ListView.view.width
                        height: Theme.px(42)
                        radius: Math.min(Theme.radius, Theme.px(9))
                        color: sel ? (isDanger ? Qt.alpha(Theme.critical, 0.24) : Qt.alpha(Theme.accent, 0.22))
                             : rowMouse.containsMouse ? Theme.bgRaised : "transparent"
                        border.width: sel ? 1 : 0
                        border.color: isDanger ? Theme.critical : Theme.accent

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 12

                            AppIcon {
                                visible: rowItem.isApp
                                Layout.preferredWidth: Theme.px(26)
                                Layout.preferredHeight: Theme.px(26)
                                source: rowItem.appEntry ? root.launcher.iconPathFor(rowItem.appEntry.icon, rowItem.appEntry.id) : ""
                                fallbackText: rowItem.appEntry ? rowItem.appEntry.name : ""
                                ink: Theme.fg
                            }

                            Rectangle {
                                visible: !rowItem.isApp
                                Layout.preferredWidth: Theme.px(26)
                                Layout.preferredHeight: Theme.px(26)
                                radius: Math.min(Theme.radius, Theme.px(7))
                                color: rowItem.sel ? (rowItem.isDanger ? Theme.critical : Theme.accent) : Qt.alpha(Theme.amber, 0.14)
                                Text {
                                    anchors.centerIn: parent
                                    text: rowItem.itemObj && rowItem.itemObj.glyph ? rowItem.itemObj.glyph
                                        : rowItem.isSearchRaw && rowItem.itemObj.kind === "calc" ? "="
                                        : rowItem.isSearchRaw && rowItem.itemObj.kind === "palette" ? ">"
                                        : rowItem.isSearchRaw && rowItem.itemObj.kind === "window" ? "󰖯"
                                        : "\u2666"
                                    color: rowItem.sel ? Theme.onAccent : (rowItem.isDanger ? Theme.critical : Theme.amber)
                                    font.family: Theme.font
                                    font.pixelSize: Theme.fontNormal
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 0
                                Text {
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    text: rowItem.isSearchMenu ? rowItem.itemObj.label
                                        : rowItem.isSearchRaw ? (rowItem.itemObj.kind === "palette" ? ">" + rowItem.itemObj.name : rowItem.itemObj.name)
                                        : rowItem.modelData.label
                                    color: rowItem.isDanger ? Theme.critical : Theme.fg
                                    font.family: Theme.fontDisplay
                                    font.pixelSize: Theme.fontNormal + 2
                                    font.weight: rowItem.sel ? Font.Bold : Font.Medium
                                }
                                Text {
                                    Layout.fillWidth: true
                                    visible: text !== ""
                                    elide: Text.ElideRight
                                    text: rowItem.isSearchMenu ? (rowItem.itemObj.menuGroup + " · " + (rowItem.itemObj.desc || ""))
                                        : rowItem.isSearchRaw && rowItem.itemObj.kind === "app" ? (rowItem.itemObj.entry.genericName || rowItem.itemObj.entry.comment || "")
                                        : rowItem.isSearchRaw && rowItem.itemObj.kind === "palette" ? rowItem.itemObj.entry.desc
                                        : ""
                                    color: Theme.fgDim
                                    font.family: Theme.font
                                    font.pixelSize: Theme.fontSmall - 1
                                }
                            }

                            // Right-hand badge or submenu chevron
                            Rectangle {
                                readonly property string bText: rowItem.isSearchMenu ? rowItem.itemObj.menuGroup
                                    : (!root.searching && rowItem.modelData.badge ? rowItem.modelData.badge : "")
                                visible: bText !== ""
                                Layout.preferredHeight: Theme.px(20)
                                Layout.preferredWidth: badgeLbl.implicitWidth + 12
                                radius: height / 2
                                color: rowItem.sel ? Qt.alpha(Theme.amber, 0.22) : Theme.surface
                                border.width: 1
                                border.color: Qt.alpha(Theme.amber, rowItem.sel ? 0.55 : 0.22)
                                Text {
                                    id: badgeLbl
                                    anchors.centerIn: parent
                                    text: parent.bText
                                    color: rowItem.sel ? Theme.amber : Theme.fgDim
                                    font.family: Theme.font
                                    font.pixelSize: Theme.fontSmall - 2
                                }
                            }

                            Text {
                                visible: rowItem.isSub
                                text: "\u203A"
                                color: rowItem.sel ? Theme.accent : Theme.amber
                                font.family: Theme.fontDisplay
                                font.pixelSize: Theme.fontLarge + 2
                                font.bold: true
                            }
                        }

                        MouseArea {
                            id: rowMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            cursorShape: Qt.PointingHandCursor
                            onEntered: {
                                if (root.searching) root.searchIndex = rowItem.index
                                else root.menuIndex = rowItem.index
                            }
                            onClicked: ev => {
                                if (root.searching) root.searchIndex = rowItem.index
                                else root.menuIndex = rowItem.index
                                if (ev.button === Qt.RightButton) {
                                    if (rowItem.isApp && rowItem.appEntry)
                                        Pins.toggle(root.pinKeyFor(rowItem.appEntry))
                                    else if (rowItem.isSearchRaw)
                                        root.launcher.noxMenu(rowItem.itemObj, rowMouse.mapToItem(null, ev.x, ev.y))
                                } else {
                                    root.activateItem(rowItem.index)
                                }
                            }
                        }
                    }
                }
            }

            // Right: Gilded Looking-Glass Curio Inspector
            Rectangle {
                Layout.preferredWidth: Theme.px(228)
                Layout.fillHeight: true
                radius: Math.min(Theme.radius, Theme.px(12))
                color: Theme.bgAlt
                border.width: 1
                border.color: Qt.alpha(Theme.amber, 0.48)

                Rectangle {
                    anchors.fill: parent; anchors.margins: 4
                    radius: Math.max(0, parent.radius - 4)
                    color: "transparent"
                    border.width: 1
                    border.color: Qt.alpha(Theme.accent, 0.28)
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 8
                    visible: root.inspected !== null

                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "\u2666"; color: Theme.amber; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontSmall }
                        Text {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: "LOOKING GLASS"
                            color: Theme.amber
                            font.family: Theme.fontDisplay
                            font.pixelSize: Theme.fontSmall - 1
                            font.letterSpacing: 1.1
                            font.bold: true
                        }
                        Text { text: "\u2666"; color: Theme.amber; font.family: Theme.fontDisplay; font.pixelSize: Theme.fontSmall }
                    }

                    Rectangle { Layout.fillWidth: true; height: 1; color: Qt.alpha(Theme.amber, 0.22) }

                    Item {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: Theme.px(56)
                        Layout.preferredHeight: Theme.px(56)
                        AppIcon {
                            anchors.fill: parent
                            visible: !!(root.inspected && (root.inspected.icon !== "" || root.inspected.kind === "app"))
                            source: root.inspected ? root.launcher.iconPathFor(root.inspected.icon, root.inspected.cls) : ""
                            fallbackText: root.inspected ? root.inspected.name : ""
                            ink: Theme.fg
                        }
                        Rectangle {
                            anchors.fill: parent
                            visible: !(root.inspected && (root.inspected.icon !== "" || root.inspected.kind === "app"))
                            radius: width / 2
                            color: Qt.alpha(Theme.accent, 0.14)
                            border.width: 1
                            border.color: Qt.alpha(Theme.amber, 0.5)
                            Text {
                                anchors.centerIn: parent
                                text: root.inspected && root.inspected.glyph ? root.inspected.glyph : "\u2666"
                                color: Theme.amber
                                font.family: Theme.font
                                font.pixelSize: Theme.px(24)
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        text: root.inspected ? root.inspected.name : ""
                        color: Theme.fg
                        font.family: Theme.fontDisplay
                        font.pixelSize: Theme.fontLarge
                        font.bold: true
                    }

                    Text {
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        visible: text !== ""
                        text: root.inspected ? String(root.inspected.subtitle || "") : ""
                        color: Theme.accent
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSmall
                    }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        maximumLineCount: 4
                        elide: Text.ElideRight
                        text: root.inspected ? String(root.inspected.comment || "") : ""
                        color: Theme.fgDim
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSmall
                        horizontalAlignment: Text.AlignHCenter
                    }

                    Item { Layout.fillHeight: true }

                    Btn {
                        readonly property var appWins: root.inspected && root.inspected.entry ? root.openWindowsFor(root.inspected.entry) : []
                        visible: appWins.length > 0
                        Layout.fillWidth: true
                        label: "Focus Window (" + appWins.length + ")"
                        onClicked: if (appWins.length > 0) { Ui.launcher = false; Windows.activate(appWins[0].id) }
                    }

                    Btn {
                        visible: !!(root.inspected && root.inspected.entry)
                        Layout.fillWidth: true
                        label: root.inspected && root.inspected.entry && root.isPinned(root.inspected.entry) ? "Unpin App" : "Pin App"
                        onClicked: if (root.inspected && root.inspected.entry) Pins.toggle(root.pinKeyFor(root.inspected.entry))
                    }

                    Btn {
                        Layout.fillWidth: true
                        active: true
                        label: root.inspected && root.inspected.kind === "sub" ? "Open Menu \u203A" : "Invoke \u21B5"
                        onClicked: root.activateItem(root.searching ? root.searchIndex : root.menuIndex)
                    }
                }
            }
        }
    }
}
