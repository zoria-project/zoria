// Config.qml — shell behavior. Everything worth changing without touching modules.

pragma Singleton
import QtQuick
import Quickshell

Singleton {
    id: root

    // --- global shell UI scale & window frame scale (75..200 %, independent of monitor resolution; presets leave them alone) ---
    property int uiScale: 100
    readonly property real uiScaleFactor: Math.max(0.75, Math.min(2.0, (uiScale || 100) / 100))
    property int frameScale: 100
    readonly property real frameScaleFactor: Math.max(0.75, Math.min(2.0, (frameScale || 100) / 100))

    // --- bar (mirrors your floating Plasma panel: top, 46 px) ---
    property int baseBarHeight: 44
    readonly property int barHeight: Math.max(20, Math.round(baseBarHeight * uiScaleFactor))
    property int barMargin: 6
    property string barPosition: "top"        // "top" | "bottom" | "left" | "right" (dropdowns follow; 7.2: a side bar stands its groups in a column)
    // panel+dock = panel plus a separate dock; panel = one integrated task panel;
    // bar = panel without the application strip. Position is a separate setting.
    property string desktopLayout: "panel+dock"
    property int basePanelIconSize: 28
    readonly property int panelIconSize: Math.max(14, Math.round(basePanelIconSize * uiScaleFactor))
    property string panelTaskLabels: "icons"
    readonly property bool taskNames: panelTaskLabels !== "icons"
    readonly property bool taskIcons: panelTaskLabels !== "names"
    property bool barAppName: false            // the focused app's name in semibold after the launcher button (PORCELAIN)
    property string barLabelStyle: "text"      // "text" | "nerd" | "icons" (state in the glyph; a number only where it is news)
    // The tonal language (STANDARD): a tint for hover and press instead of inverted colours, what is on in a soft accent
    // container, pills instead of outlines, icons before words, sentence case instead of SHOUTED LABELS and [ brackets ].
    property bool tonal: false
    property bool barIslands: false             // the bar's groups sit on soft rounded islands of their own
    property var barIslandTints: ({})           // group name -> colour: that island's edge and a faint wash of it (REDLINE); none = the bar's own
    property bool workspaceHeart: false         // the wide pill of the current one holds a heart instead of its number
    property bool workspacePills: false         // workspaces as round marks; the current one a wide pill
    // The window scanner and the window menu (modules/scan): "hud" = corner marks and tags on the windows and a wheel
    // of actions under the pointer (MAXIMALIST); "inspector" = dashed outlines, an Inspector panel and a column menu
    // with a submenu (SLAB WORKSPACE).
    property string scannerStyle: "hud"
    // SONAR (services/Sonar.qml): a notice when a program reaches a host it never reached before (browsers and the like
    // stay quiet; "Not for …" in the notice silences one more). Off unless asked for: the user, 2026-12-21, too many of them
    property bool sonarNewHosts: false
    property string avatar: ""                  // your picture (a path, ~ allowed); "" = ~/.face, ~/.face.icon or the account's
    // The gap kept round the bar: an integrated panel lies flush with the screen edge, except under the tonal language,
    // where it floats like everything else (barMargin away from the edges, with rounded ends).
    readonly property bool barIntegrated: desktopLayout === "panel" || desktopLayout === "bottom-panel"
    readonly property int barInset: barIntegrated && !tonal ? 0 : barMargin
    property string meterStyle: "ascii"        // "ascii" | "blocks" | "nerd"
    // Structural families selected by presets.  These are deliberately
    // independent from colours: a historical preset changes construction,
    // density and motion rather than merely repainting the same QML.
    property string surfaceStyle: "hud"        // hud | glass | flat | bevel | slab
    property string barStyle: "hud"            // hud | taskbar | plasma | frontpanel | deskpanel | workbench
    property string dockStyle: "floating"      // floating | shelf | taskstrip | nextstep | none
    property string notificationStyle: "hud"   // hud | toast | balloon | dialog | motif
    property string motionStyle: "snappy"      // none | snappy | fluid | mechanical
    property int workspaceColumns: 0
    property int workspaceGroupSize: 0
    property string workspaceGroupNames: ""
    property int workspaceCellSize: 0
    property int workspaceRadius: 0
    property int workspaceBorder: 1
    property int workspaceGap: 2
    readonly property int motionDuration: motionStyle === "none" ? 0 : motionStyle === "ritual" ? 380 : motionStyle === "mechanical" ? 70 : motionStyle === "fluid" ? 320 : 120
    readonly property int motionEasing: motionStyle === "mechanical" ? Easing.Linear : motionStyle === "fluid" ? Easing.OutQuint : Easing.OutCubic
    // which modules the bar shows, in this fixed order; remove a name to hide it
    property var barModules: ["launcher", "workspaces", "overview", "media",
        "cpu", "mem", "gpu", "temp", "timer", "downloads", "awake",
        "net", "bt", "vol", "mic", "bat", "kbd",
        "clip", "shot", "nite", "game", "tray", "panels", "admin", "control", "clock"]      // also: "session" (your name: lock, log out, shut down)
    function barHas(name) { return barModules.indexOf(name) >= 0 }
    // the bar's groups, left to right (ROADMAP Open work 7.2; modules/bar/Bar.qml arrange()); a group left out keeps its default place
    readonly property var barGroups: ["launcher", "workspaces", "media", "tasks", "load", "transient", "status", "tail"]
    property var barOrder: ["launcher", "workspaces", "media", "tasks", "load", "transient", "status", "tail"]
    // panels of your own on any edge (modules/bar/UserPanel.qml, services/DeskWidgets.qml):
    // {id, edge: top|bottom|left|right, float, align: start|center|end, hide: never|autohide, reserve, blocks: [...]}
    property var userPanels: []
    // 7.2: the chips of the bar's status island, in the order they stand (modules/bar/Island.qml arrange()); a chip left
    // out keeps its default place. The bar and the dock are entries of the panel list (services/DeskWidgets.qml panels)
    // whose fields are the settings they always had (barPosition, barIslands, barMargin, dockStyle, dockVisibility…).
    readonly property var barStatusChips: ["net", "bt", "vol", "mic", "bat", "kbd", "clip", "shot", "nite", "tray"]
    property var barStatusOrder: ["net", "bt", "vol", "mic", "bat", "kbd", "clip", "shot", "nite", "tray"]
    // Edit Desktop: blocks that stand in the middle of the bar, and how much of its edge the bar takes (from, to, in percent).
    // A block dragged out of its group stands in barOrder by itself, as "@clock" (modules/bar/barLayout.js).
    property var barMiddle: []
    property var barSpan: [0, 100]
    property int barSideWidth: 0                   // of the bar on a side: 0 narrow, as wide as its pictures need; from 120 the wide one, with names
    property string barVisibility: "always"        // "always" | "autohide" (until the pointer touches the edge) | "dodge" (gives way to windows)
    property bool barOff: false                    // no bar at all; Edit Desktop's shelf has it, to bring it back
    property var dockBlocks: []                    // blocks the dock holds after its applications
    // Qt date/time format strings (see Qt.formatDateTime)
    property string clockFormat: "HH:mm"
    property string clockDateFormat: ""       // "ddd dd MMM" etc., empty = time only

    // --- launcher ---
    property int baseLauncherWidth: 680
    property int baseLauncherHeight: 520
    property int baseLauncherWideWidth: 860       // command palette / job output
    property int baseLauncherWideHeight: 600
    readonly property int launcherWidth: Math.round(baseLauncherWidth * uiScaleFactor)
    readonly property int launcherHeight: Math.round(baseLauncherHeight * uiScaleFactor)
    readonly property int launcherWideWidth: Math.round(baseLauncherWideWidth * uiScaleFactor)
    readonly property int launcherWideHeight: Math.round(baseLauncherWideHeight * uiScaleFactor)
    property int launcherResults: 200         // how many rows RUN keeps after ranking
    // "palette" = the RUN window: a field and one list (in the middle, or at the panel's corner: launcherAnchored),
    // "menu" = a popup with categories and favourites, "grid" = the same over the whole screen,
    // "two-pane" = the glass menu: programs on the left, places on the right,
    // "columns" = a column browser with a path line and a shelf, "looking-glass" = one cascading column,
    // "descent" = the same column in GHOST's dress, with the outlines of the levels gone into behind it,
    // "cascade" = the plain start menu: a box of rows, a second box beside it (CascadeMenu.qml),
    // "deck" = categories, results and an inspector side by side (launcherDeckTiles: the results as tiles).
    // (Renamed 2026-12-10, ROADMAP 73: the old names were other products' names; Settings.renamedValues maps them.)
    // Layouts without a separate dock always attach the launcher to a panel corner.
    property string launcherStyle: "palette"
    property string launcherCorner: "left"
    property int bevelDepth: 2                // thickness of raised and sunken bevel edges, px
    property bool launcherAnchored: false     // the palette at the panel's corner even when the dock is separate (the old "compact")
    property bool launcherDeckTiles: false    // the deck's results as tiles (the old "atelier")
    property bool launcherAppsTab: false      // Search / Apps tabs in the palette launcher: an Apps view with a grid of every application
    property bool launcherScan: false         // the palette names what is selected on a card beside the list (GHOST, IdentCard.qml)
    property int launcherGridColumns: 0       // app grid columns, 0 = fit to width
    property int launcherIconSize: 0          // app grid icon px, 0 = by launcher style

    // --- dock (pinned + running apps) ---
    // .desktop IDs without extension — same launchers as your Plasma icontasks.
    property var dockPins: ["nemo", "firefox", "Alacritty"]
    property bool dockPerDesktop: true   // running apps of the current virtual desktop only
    property bool dockPinsPerWorkspace: false   // with dockPerDesktop: each workspace its own pinned apps (services/Pins.qml)
    // yours, whatever the look (ROADMAP 70): applications put on the desktop as shortcuts (desktop ids, in order) and
    // the pictures you gave applications in place of their own icon (desktop id -> a picture's path)
    property var desktopShortcuts: []
    property var desktopFiles: []
    property var iconOverrides: ({})
    property var ownPalettes: ({})            // palettes you made and named (services/Themes.qml): name -> its colours
    property var dockWorkspacePins: ({})        // workspace number -> pinned desktop ids; a missing one uses dockPins
    property int baseDockIconSize: 40
    readonly property int dockIconSize: Math.max(20, Math.round(baseDockIconSize * uiScaleFactor))
    property real dockHoverScale: 1.10     // hovered icon size multiplier
    property int dockBounce: 3             // hover bounce height in px
    // Plasma panel visibility modes:
    //   "always"   always visible, windows are kept out of its area (reserves space)
    //   "autohide" hidden; touch the bottom edge to reveal
    //   "dodge"    visible, hides while the focused window overlaps it (Plasma "Dodge windows")
    //   "cover"    always visible, windows may go over it
    property string dockVisibility: "autohide"
    property int dockHideDelay: 1200       // ms after the pointer leaves
    // "top" = dock always above windows, "bottom" = windows may cover it
    property string dockLayer: "top"
    property bool dockLabels: false        // app name under every icon
    property bool dockMagnify: false       // a bell of magnification around the pointer with a spring settle (PORCELAIN)
    property bool dockTiles: false         // NEXTSTEP utility tiles in the vertical dock: clock, load, battery, Recycler
    property bool dockRunning: true        // also show running apps that are not pinned

    // "theme"  your icon theme · "mono" upstream shapes in the local foreground colour
    // "native" the shell draws its own tiles instead of using the icon theme
    property string iconStyle: "theme"
    property string presetIcons: "preset"       // "icons" / "system": a preset's one-colour icons left out (Settings.presetIconStyle)
    // Runtime cache buster. Settings increments it after KDE finishes changing icon theme.
    // The shell's own icon theme (empty = follow the desktop). It never writes KDE: see zoria-helper shell-icons.
    property string shellIconTheme: ""
    property bool iconThemeMonochrome: false // Runtime metadata; independent of desktop presets.
    property int iconRevision: 0

    property var enabledPlugins: []

    // --- clipboard ---
    // wl-clip-persist keeps contents alive after the source app closes, but it breaks
    // pasting in some apps (Electron, terminals) — off by default
    property bool clipboardPersist: false

    // --- notifications ---
    property int notifTimeout: 6000
    property int notifMaxPopups: 4
    property int notifHistoryMax: 80
    // applications whose notices never pop up (still kept in the notification centre); by the group key Notifs.groupKey gives
    property var notifMuted: []
    property bool notificationColorImages: false // app icons and attached images keep colour
    property bool notificationScrollable: true   // long bodies scroll inside the card
    property string controlStyle: "hud"          // "hud" | "compact" | "classic" | "dashboard" | "cards"
    property bool controlScan: false             // your picture as a scan, name and machine under CONTROL's title (IdentStrip.qml)
    // Buttons shown in CONTROL's quick grid. This is separate from the block
    // layout so individual toggles can be hidden without hiding QUICK entirely.
    property var quickToggles: ["wifi", "bluetooth", "night", "dnd", "mute", "mic", "awake", "remind", "mail"]
    function quickHas(name) { return quickToggles.indexOf(name) >= 0 }

    // --- media cards / popup ---
    property bool mediaColorArt: false       // album cover in colour instead of grayscale
    property bool mediaScrollText: true      // marquee long title and artist

    // --- volume OSD (Plasma may show its own — set false in that case) ---
    property bool osdEnabled: true

    // --- sleep lock ("caffeine": admin POWER, control center, bar chip while on) ---
    property bool sleepLockLid: false      // also ignore closing the laptop lid

    // --- night light (KWin Night Color, constant mode while on) ---
    property int nightTemperature: 4000

    // --- screenshots (spectacle) ---
    property string screenshotDir: "Pictures/Screenshots"   // relative to $HOME
    property bool screenshotText: true                      // read the text in each screenshot (ShotText.qml): COPY TEXT on its notice

    // --- screen recording (gpu-screen-recorder through the portal, or spectacle) ---
    property string recordDir: "Videos"     // relative to $HOME
    property int recordFps: 60
    property bool recordSound: true        // what the speakers play, never the microphone (until 2026-12-23 recordAudio, off, and every preset kept its own)
    property int gifWidth: 640
    property int gifFps: 15

    // --- themes and wallpapers ---
    property string qtPreset: "Follow desktop"
    property string gtkPreset: "Follow desktop"
    property bool themeToKde: true          // write + apply a KDE colour scheme to match
    property string terminalPalette: "shell" // the console follows the desktop; a name: one of assets/terminal-palettes.json. Was: Independent console palette, selected by preset.
    property bool themeToTerminal: true     // alacritty colours
    property bool themeToShell: true        // fish colours
    property string fastfetchProfile: "maximalist"
    property bool presetFetch: true         // fish's fastfetch shows the preset's fetch (services/FetchLogo.qml); off: your own ~/.config/fastfetch, or the hare
    property string wallpaperDir: "Pictures/Wallpapers"   // relative to $HOME, or absolute
    property string presetWallpaper: ""         // the preset's own desktop picture (assets/wallpapers/<file>); "" = none
    property string presetScene: ""             // the preset's living desktop (vendor/scrim/scenes/<folder>, drawn by SCRIM); its still picture stands for presetWallpaper
    // critical warnings (services/Alerts.qml): the bar's module turns red and a card stays pinned until acknowledged
    property bool alertsEnabled: true
    property int alertBattery: 5               // % on battery; 0 never
    property int alertDisk: 95                 // % of a disk in use; 100 never
    property int alertTemp: 95                 // °C of the processor
    property bool alertSmart: true             // a drive reports it is failing
    property bool alertOom: true               // the kernel stopped a program for lack of memory
    property bool alertUnits: true             // a service is in the failed state
    // NOX, the local agent (services/Nox.qml, PRESETS D40): its llama-server, the folder it works in, the model
    property string noxServer: "http://127.0.0.1:8080"
    property string noxWorkspace: ""           // "" = the folder of the first file sent along, else its own scratch folder
    property string noxModel: ""               // "" = whatever the server serves
    // what it is for and what it may do (ROADMAP 25; the panel's row of switches sets the same)
    property string noxMode: "general"         // general | desktop (acts on the desktop) | code (a project)
    property string noxWrite: "ask"            // changing files: ask | allow | never
    property string noxExec: "ask"             // running commands (always in its sandbox): ask | allow | never
    property string noxOutside: "ask"          // a path outside its folder: ask | allow | never
    // its model: where GGUF files are looked for besides the usual folders, the one last started here, how to start it
    property string noxModelDirs: ""           // more folders, separated by colons
    property string noxDownloadDir: "~/models" // where SYSADMIN → COMPUTE puts the models it downloads
    property string noxModelFile: ""           // the file last started from the panel
    property string noxServerArgs: "--jinja -c 16384"    // what llama-server gets besides the model and the port
    // where else in the shell NOX is offered: each can be switched off on its own; off, nothing of it shows there and
    // nothing goes to a model from there (ROADMAP 25, PRESETS D45)
    property bool noxInLauncher: true          // "?" in the launcher asks NOX
    property bool noxInFiles: true             // Send to NOX on a right click (desktop, launcher results, the file manager)
    property bool noxInStrata: true            // STRATA: a summary of the day
    property bool noxInSonar: true             // SONAR and the scanner: what a program does, and on the network
    property bool noxInSysadmin: true          // SYSADMIN: ASK NOX about what a view shows
    property bool noxInZoriafs: true           // ZORIAFS: read the agent-safe /zoria view and ask before writing controls
    property bool noxAutoStart: false          // start that file when NOX wakes and no server answers
    property int noxUnloadAfter: 5             // idle minutes before NOX lets its models go (ROADMAP 198); 0 keeps them
    // STRATA, the day journal (services/Journal.qml, PRESETS D42): what it keeps, on this computer only, and where your words go
    property bool journal: true                // keep the day at all
    property bool journalApps: true            // which application was in front, and how long (its name only)
    property bool journalMusic: false          // what played (off unless you ask: the user, 2026-12-10)
    property bool journalReminders: true       // tasks and habits with a time are announced at that time (services/Duties.qml)
    property string journalDir: "Documents/Journal"   // relative to $HOME: one markdown file a day
    // LOCKET, the passwords and the keys (services/Locket.qml, PRESETS D43)
    property int locketClearSecs: 20           // a copied password leaves the clipboard after this
    property int locketLength: 24              // GENERATE: how many characters
    property bool locketSymbols: true          // GENERATE: symbols as well as letters and digits
    property int locketWarnDays: 30            // SHARDS: a key this close to its end is marked
    property bool wallpaperFromPreset: true     // the desktop shows the preset's picture; choosing your own turns this off
    // where your events live: .ics files or vdir folders, comma-separated (bin/zoria-helper agenda; nothing is fetched)
    property string calendarSync: "manual"
    property string calendarSources: "~/.local/share/evolution/calendar, ~/.local/share/calendars, ~/.calendars, ~/.local/share/zoria/calendar"
    property bool wallpaperTheme: false     // rebuild the palette from every new wallpaper
    property bool wallpaperThemeOpposite: false   // colours from the wallpaper take the other side: light panels on a dark picture, dark on a light one

    // --- lock screen (extras/install-lockscreen.sh) ---
    // the panels (services/Panels.qml; Settings → Apps → Panels): which are switched off, their order in the menus
    // (empty: the built-in one), and which of the hosted ones stay running when closed (their "tray")
    property var panelsOff: []
    property var panelsOrder: []
    property var panelsTray: []
    // RAVEN, files between your computers on one network (services/Raven.qml, ROADMAP 27). Off: no port is open.
    property bool ravenOn: false
    property string ravenName: ""              // what this computer is called to the others ("" = its host name)
    property string ravenDir: "~/Downloads/RAVEN"   // where what arrives is put
    property bool wallpaperDetails: true
    property bool ravenDrive: false               // the drive: a Syncthing of RAVEN's own (services/RavenDrive.qml)
    // the picture on that card: "icon" the selected result's | "portrait" yours (IdentScan.qml) | "portrait-first" yours until
    // something is typed or picked, then the result's
    property string launcherScanShows: "icon"
    property bool lockScan: false           // the shell's own lock with GHOST's identity scan instead of hyprlock (PRESETS D44)
    property bool lockFollowTheme: true     // the locker uses the colours and fonts set here
    property bool lockShowMedia: true       // what is playing (title and artist)
    property bool lockShowBattery: true
    property bool lockShowNotifCount: true  // only how many are waiting, never their text
    property bool lockShowLayout: true

    // --- audio visualizer (cava in raw mode) ---
    property bool visualizer: true          // run while music plays
    property bool visualizerDesktop: false  // big radial HUD on the desktop layer (off)
    property int visualizerSize: 720        // desktop HUD size in px
    property string mediaPosition: "left"
    property string mediaSpectrumPosition: "before"
    property int mediaTitleLimit: 48
    property string visualizerStyle: "mirror" // bars | mirror | wave | dots | radial

    // --- ambience ---
    property bool crtEffects: true         // scanlines + film grain on panels
    property real scanlineOpacity: 0.22
    property real grainOpacity: 0.045
    property bool typewriter: true         // panel headers type themselves out
    property int typewriterSpeed: 14       // ms per character
    property bool decrypt: false           // panel headers decrypt themselves instead (PRESETS D41; GHOST and its sub-presets)
    property int decryptSpeed: 18          // ms per step
    // "thermoptic camouflage": bar and dock fade out after this many seconds idle (0 = off)
    property int idleFadeSeconds: 120
    property bool reducedMotion: false              // cuts instead of fades; no jitter, pulse or drift
    // Desktop icons (PRESETS 0.8): volumes, home and trash as a column at one edge
    property bool desktopIconsOn: false
    property string desktopIconSide: "right"        // left | right
    property var desktopIconItems: ["volumes", "home", "trash"]
    property bool desktopIconLabels: true
    property int desktopIconSize: 40
    property string snowMode: "off"
    property int snowDensity: 48        // flakes per megapixel
    property bool snowCat: true
    property bool desktopHare: false
    property string hareName: ""              // what you call the rabbit; empty: no name
    property string hareHead: "nothing"       // what it wears (modules/desktop/hareShape.js: HEADWEAR, BODYWEAR, DYES)
    property string hareBody: "nothing"
    property string hareDye: "own"            // the colour of its wool and cloth; own: as sewn
    property bool hareDresses: true           // it dresses itself where you chose nothing (modules/desktop/burrow.js)
    property string hareSide: "right"
    property int hareSize: 3
    property bool penguins: false             // WPenguins, on the windows (services/Penguins.qml)
    property int penguinCount: 8              // on each screen
    property bool desktopHints: false               // a faint line of keys on the empty desktop (presets whose bar says little)
    property bool barClockOrnaments: true           // the two fans beside the centred clock (MIDNIGHT); off = the clock alone
    property bool barCenterClock: false            // the hour in the middle of the bar between two sunburst fans
    // Glass and modern presets (PRESETS 7-11, 16): a two-stop gradient edge, neon glow, aurora ribbons, hairlines, frost
    property var borderGradient: []                 // [from, to]: the edge of glass surfaces (empty = the single border colour)
    property int borderDash: 0                      // > 0: panel frames drawn as dashes of this many px (REDLINE's pixel frames); 0 = solid
    property real glow: 0                           // 0..1: a coloured glow on principal surfaces and active text (neon.glow)
    property color glowColor: "#FF2BD6"
    property string appearance: "light"             // light | dark | auto (follows the platform colour scheme); PORCELAIN
    property bool glitch: false                     // a 120 ms chromatic offset on arrival (registered; not built yet)
    property bool auroraOn: false                   // slow ribbons over the desktop layer
    property real auroraSpeed: 1.0                  // 1 = one drift in 60 s
    property color auroraA: "#5CFFC3"
    property color auroraB: "#B57CFF"
    // Settings that belong to one compositor (shown only there; written into its generated part by scripts/adapters).
    property string hyprLayout: "preset"            // preset | dwindle | master | scrolling | floating (tiling off)
    property int hyprGapsIn: -1                     // -1 = the preset's
    property int hyprGapsOut: -1
    property string hyprBlur: "preset"              // preset | on | off
    property bool hyprAnimations: true
    property bool hyprFollowMouse: true             // the focus follows the pointer
    property string wfTiling: "preset"              // preset | on | off (simple-tile)
    property bool wfAnimations: true
    property bool wfWobbly: false                   // wobbly windows
    property bool wfFollowFocus: false              // the focus follows the pointer (follow-focus)
    property bool themeToZed: true                  // the Zed editor started from this session wears the preset (private profile)
    property int screensaverMinutes: 5              // 0 = never; the screens go dark and something small moves (modules/osd/Screensaver.qml)
    property string screensaverStyle: "clock"       // clock | starfield | bounce | blank
    property string screensaverText: ""             // the bouncing word ("" = ZORIA)
    property bool flatBorders: false                // flat surfaces keep a hairline border (POLAR LIGHT, BLACK/RED)
    property bool panelTasks: false                 // labelled task buttons in the top panel while a separate dock exists
    property bool panelTaskGroup: true              // one task button per application; off = one per window, labelled with its title
    property string launcherLabel: ""               // words next to the launcher button's glyph ("Applications")
    property bool panelTaskPins: true               // the task strip also shows pinned launchers; off = open windows only (the dock holds the launchers)
    property var desktopMenuItems: ["terminal", "workspaceTerminal", "launcher", "separator", "arrange", "settings", "admin", "reload"]
    property bool desktopMiddleWindows: false
    property string desktopLeftClick: "none"        // a left click on the empty desktop: "none" (as Plasma; the desktop menu has Edit Desktop…) | "edit" (straight into the edit mode, ROADMAP Open work 7.1)
    property var desktopWidgets: []                 // widgets on the desktop: {id, kind, screen, x, y, w, h, text} (services/DeskWidgets.qml)
    property string ringButton: "middle"            // what opens the window ring under the pointer: middle | super (Super + middle: the plain click is the program's) | off
    property string switcherStyle: "list"           // Alt+Tab on Wayfire: list (a classic vertical list of windows, drawn by the shell) | native (the compositor's own switcher)
    property real frost: 0                          // 0..1: frosted bar and floating panels only (POLAR LIGHT)
    // Retrofuture motifs (PRESETS D34): a panel's two opposite corners cut off (px; square surfaces only), a light along the
    // top edge of every surface (machined metal, a glass rim), a status line in the accent colour along the bar's inner
    // edge, a ribbed grille in the bar (a ceramic appliance's vents)
    property int cornerCut: 0
    property color edgeLight: "transparent"
    property bool barRule: false
    // ATTACHE (ROADMAP 31): the slab's rule along the bottom of a surface in a colour of its own (transparent: the accent),
    // and the launcher button drawn as a round dot in the critical red, the one accent of that look
    property color slabRule: "transparent"
    property bool launcherDot: false
    property bool statusLeds: false
    property bool checkerTrim: false
    property bool arcana: false                  // tarot: card frames, favourites and the way out as cards, the aces as sliders (components/Arcana*.qml)
    property bool ribs: false
    property string presetName: ""                  // the preset last applied (for "My changes")
    property string frameFrom: ""                   // Native frame slot: the preset the compositor frame comes from ("" = the preset itself)
    property string toolkitFrom: ""                 // Toolkit and icons slot: the preset the toolkit scheme comes from
    property bool prefsPanes: false                 // CONTROL as a Preferences window: icon row on top, a pane below (NEXTSTEP)
    property bool liveGreen: false                  // running / live state in gaslamp green instead of the accent
    // AERO simulated glass controls (real layer-shell background blur is not
    // available on the current KWin path).
    property real aeroGloss: 0.34
    property color aeroGlowTint: "#78c9ff"
    property bool aeroStartOrb: true
    // Glass recipe (PRESETS 0.5, 6.3): tint over compositor blur, vertical gradient, diagonal band, light/dark borders.
    property color glassTint: "#4F8FD6"
    property real glassTintAlpha: 0.55
    property bool glassHighlightBand: true
    property string frameVariant: "Sky"       // assets/frame-variants.json; sets glassTint + aeroGlowTint
    property bool glowFromIcon: true          // taskbar hover glow takes the icon's dominant colour
    property bool jumpLists: true             // right-click a taskbar icon for its jump list
    property string blurFallback: "protocol"  // protocol = ask the compositor; none = flat tint, no request
    property string workspaceNames: "One,Two,Three,Four"

    // --- admin panel shells: native QML PTYs (LOG for actions + SHELL for you) ---
    property bool adminEmbeddedTerminal: true   // needs the QMLTermWidget module

    // --- floating panels (bar PANELS menu, launcher >diag >timer >notes >netmon >dl >sched) ---
    property bool timerKeepAwake: true            // sleep lock while a countdown runs
    property string notesDir: "Documents/notes"   // relative to $HOME, markdown files
    property string downloadDir: "Downloads"      // relative to $HOME
    property int downloadParallel: 2
    property real netAlertMbps: 20                // notify when upload stays above this (0 = off)

    // --- apps ---
    property bool mediaBrowsers: false          // a browser tab that plays counts as a media player (off: only real players)
    property string terminal: "alacritty"
    property string fileManager: "zoria-files"   // INDEX, the shell's own (the user, 2026-12-10: the panels still opened another one)

    // 7.7 cart
    // CART (services/Cart.qml) starts a Steam game inside gamescope when asked: the default here, and a game's own choice
    // in cartGamescopeGames (appid -> { on, full, scale, fps }; a key left out takes the default). Without gamescope
    // installed the game starts as usual and CART says why.
    property bool cartGamescope: false            // games from CART run in gamescope
    property bool cartGamescopeFull: true         // full screen (-f)
    property string cartGamescopeScale: "fit"     // fit | stretch | integer (-S)
    property int cartGamescopeFps: 0              // frame limit (-r); 0 = none
    property var cartGamescopeGames: ({})
    // the volume (0..1) of each application by its name (Audio.appId: lower case, no .exe), set even while it is not playing;
    // put on its sound as soon as it plays (services/Audio.qml)
    property var audioAppVolumes: ({})

    // --- first run (modules/help/Welcome.qml): shown once, at the first start of a session; >welcome opens it again ---
    property bool welcomeDone: false
    // a word about support (services/Support.qml, ROADMAP 202): one notification every six months, never in the first month
    property bool supportNote: true

    // 7.7 default: CART as the default interface (install.sh's "Interface" page, Settings → Apps → CART). cartAtStart opens
    // CART when the session starts (leaving it reaches the desktop); cartPadGuide lets the pad's guide button open CART
    // from the desktop (zoria-cart pad --guide; on when CART is the default interface).
    property bool cartAtStart: false
    property bool cartPadGuide: false
    // CART's own music player (services/Cart.qml) is an MPRIS player while it has a track: leaving CART keeps the music
    // playing, steered from the bar, the media keys or playerctl. Off: the music stops when CART is left.
    property bool cartMusicKeeps: true
}
