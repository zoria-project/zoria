// Theme.qml — the whole look in one place.
//
// Do NOT rename this singleton to "Palette": QtQuick ships a built-in Palette
// type that shadows it (every color resolves to undefined and rectangles
// fall back to white).
//
// Colors with alpha use #AARRGGBB (alpha FIRST).
// Base values come from your KDE color scheme, reduced to pure black & white.

pragma Singleton
import QtQuick
import Quickshell

Singleton {
    id: root

    // --- backgrounds ---
    property color bg: "#0c0d0f"
    property color bgAlt: "#121417"
    property color bgRaised: "#1a1c1f"
    property color scrim: "#b8000000"

    // --- text ---
    property color fg: "#e8ecf0"
    property color fgDim: "#82868c"
    property color fgFaint: "#4a4d52"

    // --- lines ---
    property color line: "#c9cdd2"     // panel frame, like your Plasma bar and dock
    property color lineDim: "#2e3136"  // inner separators

    // --- accent: in monochrome the accent is inversion (white bg, black text) ---
    property color accent: fg
    property color onAccent: bg
    property color critical: "#ff5f46" // errors/critical only
    property color amber: "#ffcd50"    // focused-window marker (DecorationFocus of your KDE scheme)
    property color liveColor: "#54c99a" // gaslamp green: what is alive, when Config.liveGreen is on
    readonly property color live: Config.liveGreen ? liveColor : accent
    property color bevelLight: "transparent"   // top and left bevel edge; transparent = derived from the surface
    property color bevelDark: "transparent"    // bottom and right bevel edge
    property color meterFill: "transparent"    // the smooth meters and sliders (GlossMeter.qml); transparent = the accent (CIRRUS: its green)
    property color surface: bg           // windows, cards and overlays (glass presets)
    property color desktop: "transparent"   // the root behind the windows when no picture is set; transparent = the same as bg (RIO: a grey root, pale windows)
    property color panel: bg             // the bar and dock

    // --- typography (fonts you already use in KDE; scaled by Config.uiScaleFactor) ---
    readonly property real uiScale: Config.uiScaleFactor
    function px(n) { return Math.round(n * uiScale) }
    property string font: "Iosevka Nerd Font"
    property string fontDisplay: "Less Perfect DOS VGA"
    property string terminalFont: "Iosevka Nerd Font Mono"
    property int baseFontSmall: 12
    property int baseFontNormal: 14
    property int baseFontLarge: 16
    property int baseFontClock: 24
    readonly property int fontSmall: Math.max(8, px(baseFontSmall))
    readonly property int fontNormal: Math.max(9, px(baseFontNormal))
    readonly property int fontLarge: Math.max(10, px(baseFontLarge))
    readonly property int fontClock: Math.max(12, px(baseFontClock))

    // --- geometry ---
    property int border: 1
    property int baseGap: 8
    property int basePad: 10
    readonly property int gap: Math.max(0, px(baseGap))
    readonly property int pad: Math.max(2, px(basePad))
    property int bracket: 6
    property int anim: 120
    property int radius: 0              // corner rounding of every box and button
    property int shadow: 0              // hard drop shadow, px offset (0 = off)
    property color shadowColor: "#80000000"
    property int shadowBlur: 0          // > 0: a soft shadow of this blur (px) instead of the hard offset block
    property int shadowDy: 0            // its vertical offset
    property bool brackets: true        // master switch for the HUD corner marks
    property color bracketInk: "transparent"   // the corner marks' own colour (NET DIVE's amber, CHROME CITY's yellow); transparent = the text colour
    readonly property color markInk: bracketInk.a > 0 ? bracketInk : fg   // the marks' colour as drawn
    property int bracketThickness: 2

    // --- surfaces: how see-through each kind of window is (1 = solid) ---
    // KWin cannot be asked for background blur from a layer-shell client, so these are
    // plain alpha over the background colour — no blur is possible from here.
    property real opacityBar: 0.92
    property real opacityDock: 0.92
    property real opacityPanel: 0.92
    property real opacityOverlay: 0.94   // control center, launcher, OSD, notifications
    function alpha(c, a) { return Qt.rgba(c.r, c.g, c.b, Math.max(0, Math.min(1, a))) }
    // panel = the bar and dock glass, surface = windows, cards and overlays; both follow bg until a preset sets them
    readonly property color glassBar: alpha(panel, opacityBar)
    readonly property color glassDock: alpha(panel, opacityDock)
    readonly property color glassPanel: alpha(surface, opacityPanel)
    readonly property color glassOverlay: alpha(surface, opacityOverlay)
    // Aero chrome has its own ink; light content palettes must not make the
    // superbar's text dark on dark glass.
    readonly property bool aeroBar: Config.surfaceStyle === "glass" && Config.barStyle === "taskbar"
    // the bevelled taskbar (KILN): the start button and the open windows are raised keys, the one in front pressed in
    readonly property bool keyBar: Config.surfaceStyle === "bevel" && Config.barStyle === "taskbar"
    readonly property color barInk: aeroBar ? "#f1f7fc" : fg
    readonly property color barDim: aeroBar ? "#c2d3e1" : fgDim

    // --- the tonal language (Config.tonal, STANDARD) ---
    // Hover and press lay a faint tint of the ink over whatever is there, so the thing under the pointer answers without
    // jumping out; what is ON sits in a soft container of the accent with the accent as its ink. Nothing inverts.
    readonly property bool tonal: Config.tonal
    // plain words: "// ", "[ ]" and CAPITALS are the voice of the terminal looks (surfaceStyle hud: GHOST's and REDLINE's families) alone
    readonly property bool plain: tonal || Config.surfaceStyle !== "hud"
    readonly property real hl: radius > 0 ? Math.min(radius, 12) : 0      // the corners of what is lit or picked: square in a square look only
    readonly property bool lightInk: fg.hslLightness > 0.6         // light text: a dark look (STARGLASS's glass, D39)
    readonly property color hoverLayer: alpha(fg, 0.07)
    readonly property color pressLayer: alpha(fg, 0.13)
    readonly property color accentSoft: alpha(accent, 0.2)       // the container of what is on
    function soft(r) { return Config.arcana ? Math.min(r, 6) : r }      // tonal pieces with a card's corners instead of pills
    readonly property color accentSofter: alpha(accent, 0.12)    // selection that should not shout (a list's current row)
    readonly property color criticalSoft: alpha(critical, 0.18)
    // Words that stay in capitals when a label is put into sentence case.
    readonly property var acronyms: ["CPU", "GPU", "RAM", "OK", "USB", "VPN", "DNS", "IP", "BT", "KDE", "GTK", "QT", "DPI", "HDR", "FPS",
        "URL", "ID", "PIN", "SSH", "PDF", "UI", "TV", "AM", "PM", "LAN", "NAS", "IPC", "JSON", "CSV", "DND", "OSD", "CRT", "RGB", "OS",
        "SSD", "HDD", "NVME", "AC", "DC", "HDMI", "VGA", "MIDI", "MPRIS", "XDG",
        // ZORIA's own applications are names, in capitals wherever they are said ("Open in STRATA", "Ask NOX")
        "ZORIA", "STRATA", "NOX", "RAVEN", "SCRIBE", "SIPHON", "FATHOM", "ALMANAC", "HOURGLASS", "TAPEDECK", "LOCKET", "TRAWL",
        "WELES", "LACQUER", "DRAGNET", "SONAR", "CAIRN", "HOARD", "TALLY", "SYSADMIN", "SCRIM"]
    readonly property var spelled: ({ "WI-FI": "Wi-Fi", "VOL": "Volume", "DISP": "Brightness", "MEM": "Memory" })
    // A SHOUTED LABEL in sentence case where the look speaks plainly ("SHUT DOWN" -> "Shut down"); anything else as it is.
    function say(s) {
        const t = String(s === undefined || s === null ? "" : s)
        if (!plain || !/[A-Z]/.test(t) || /[a-z]/.test(t)) return t
        let first = true
        return t.replace(/[A-Z][A-Z0-9'-]*/g, w => {
            const keep = acronyms.indexOf(w.replace(/[^A-Z0-9]/g, "")) >= 0
            const out = spelled[w] ? spelled[w] : keep ? w : first ? w.charAt(0) + w.slice(1).toLowerCase() : w.toLowerCase()
            first = false
            return out
        })
    }
    // A title and what it is about: "// JOBS", "RUN // 5 results" in the terminal looks, "Jobs", "Run  ·  5 results" elsewhere.
    function head(s) {
        const t = String(s === undefined || s === null ? "" : s)
        return plain ? t.replace(/^\/\/ +/, "").split(/ +\/\/ +/).map((x, i) => i === 0 ? say(x) : x).join("  ·  ") : t
    }
    // The accent for small text on a card: the accent itself where it can be read there, else the text's own colour (a pale
    // accent on a white card, as in SKY GLASS, is a fill and not an ink).
    function luminance(c) { const f = v => v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4); return 0.2126 * f(c.r) + 0.7152 * f(c.g) + 0.0722 * f(c.b) }
    // the glass presets' own paper (the Settings, title bars, panels and balloons of CIRRUS and LAGOON): white with dark ink,
    // and on a dark glass (STARGLASS) dark with light ink, never the one's ink on the other's paper
    function glassHue(s, l) { return Qt.hsla(Math.max(0, Config.glassTint.hslHue - 0.021), Config.glassTint.hslHue < 0 ? 0 : s, l, 1) }      // LAGOON's glass is green
    readonly property color aeroPaper: lightInk ? bgAlt : "#f5f7fa"
    readonly property color aeroPaperLow: lightInk ? bg : "#f0f5fa"            // the lower end of a balloon
    readonly property color aeroPaperEdge: lightInk ? line : glassHue(0.226, 0.585)
    readonly property color aeroFrame: lightInk ? bgRaised : glassHue(0.365, 0.79)
    readonly property color aeroInk: lightInk ? fg : "#222222"
    readonly property color aeroInkDim: lightInk ? fgDim : "#777777"
    readonly property color aeroHead: lightInk ? accentInk : "#003399"
    readonly property color aeroLink: lightInk ? accentInk : "#0066cc"
    readonly property color aeroField: lightInk ? bgRaised : "#ffffff"
    readonly property color aeroFieldLow: lightInk ? bg : "#e4eaf0"
    readonly property color aeroFieldEdge: lightInk ? lineDim : "#8c9baa"
    readonly property color aeroHot: lightInk ? alpha(accent, 0.35) : "#cce4f7"
    readonly property color onCritical: luminance(critical) > 0.18 ? "#141414" : "#ffffff"          // whichever stands out more on it
    function raised(a) { return Qt.tint(bg, lightInk ? Qt.rgba(1, 1, 1, a) : Qt.rgba(0, 0, 0, a * 0.7)) }          // a step off the ground, seen on dark and on pale
    readonly property color accentInk: { const a = luminance(accent), b = luminance(bgAlt); return (Math.max(a, b) + 0.05) / (Math.min(a, b) + 0.05) >= 3 ? accent : fg }
    // the smooth meters: the fill in the accent, darker where a pale one would be lost on the groove (LAGOON's mint)
    readonly property color meterGroove: lightInk ? Qt.tint(bgRaised, Qt.rgba(1, 1, 1, 0.08)) : aeroBar ? "#dfe7f0" : Qt.darker(bgAlt, 1.09)
    readonly property color meterInk: {
        if (meterFill.a > 0) return meterFill
        let c = live
        const g = luminance(meterGroove)
        const apart = x => { const l = luminance(x); return (Math.max(l, g) + 0.05) / (Math.min(l, g) + 0.05) }
        for (let i = 0; i < 6 && apart(c) < 2.4; i++) c = lightInk ? Qt.lighter(c, 1.15) : Qt.darker(c, 1.15)
        return c
    }
    // A name set off as a tag: "[ FIREFOX ]" in the terminal voice, the name itself elsewhere.
    function tag(s) { return plain ? String(s) : "[ " + String(s).toUpperCase() + " ]" }

    // Nerd Font (Material Design) glyphs, kept in one place.
    function g(codepoint) { return String.fromCodePoint(codepoint) }
    property string gApps: g(0xF003B)
    property string gBell: g(0xF009A)
    property string gControl: g(0xF062E)   // md-tune
    property string gTerminal: g(0xF018D)
    property string gServer: g(0xF048B)
    property string gOverview: g(0xF056E)
    property string gPlay: g(0xF040A)
    property string gPause: g(0xF03E4)
    property string gNext: g(0xF04AD)
    property string gPrev: g(0xF04AE)
    property string gMusic: g(0xF0387)
    property string gPower: g(0xF0425)
    property string gLock: g(0xF033E)
    property string gLogout: g(0xF0343)
    property string gRestart: g(0xF0709)
    property string gSleep: g(0xF04B2)
    property string gClose: g(0xF0156)
    property string gSearch: g(0xF0349)
    // Nerd Fonts Material Design glyphs used by compact bar modules.
    property string gCpu: g(0xF035B)
    property string gMemory: g(0xF13D3)
    property string gGpu: g(0xF08BE)
    property string gTemp: g(0xF050F)
    property string gTimer: g(0xF051B)
    property string gDownload: g(0xF01DA)
    property string gAwake: g(0xF02E3)
    property string gNetwork: g(0xF06F3)
    property string gBluetooth: g(0xF00AF)
    property string gVolume: g(0xF057E)
    property string gMic: g(0xF036C)
    property string gBattery: g(0xF0079)
    property string gBatteryCharging: g(0xF0084)
    property string gKeyboard: g(0xF030C)
    property string gRecord: g(0xF044A)
    property string gGamepad: g(0xF0296)
    // the window menu (modules/scan)
    property string gPin: g(0xF0403)
    property string gOnTop: g(0xF003E)      // md-arrange-bring-to-front
    property string gKill: g(0xF068C)       // md-skull
    property string gMoveTo: g(0xF0735)     // md-arrow-right-bold-box
    property string gFloat: g(0xF05B2)      // md-window-restore
    property string gScan: g(0xF01A3)       // md-crosshairs
}
