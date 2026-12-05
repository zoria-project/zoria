pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root
    property var profiles: ({})
    readonly property var aliases: ({"MAINFRAME GREEN": "ibm", "COBALT BENCH": "amiga", "VGA BLUE": "dos", "PROGMAN": "win31", "SLAB WORKSPACE": "nextstep", "DRAWERS": "amiga", "BLACK/RED": "bsd", "SKY GLASS": "aero", "FRUTIGER": "aero", "PORCELAIN": "tahoe", "MS-DOS": "dos", "WINDOWS 3.1": "win31", "IBM 3270": "ibm", "AMIGA WORKBENCH": "amiga", "BLACK/RED BSD": "bsd"})
    readonly property string themeProfile: aliases[Themes.current] || String(Themes.current || "").toLowerCase()
    // Colours taken from the wallpaper have no named console palette: the console then follows the shell's live colours,
    // whatever palette the preset had named. A colour pack without a palette of its own does the same under "auto".
    // Applying a preset clears Themes.current, and the preset's palette is back.
    readonly property string profile: Themes.current === "WALLPAPER" ? "shell"
        : Config.terminalPalette !== "auto" ? Config.terminalPalette
        : !Themes.current ? Config.fastfetchProfile : profiles[themeProfile] ? themeProfile : "shell"
    readonly property var seeds: profile === "shell" ? [String(Theme.bg), String(Theme.fg), String(Theme.accent), String(Theme.critical), String(Theme.amber)]
        : profiles[profile] || profiles.terminal || ["#101315", "#c6d0d5", "#78a5bd", "#e77777", "#d5b66e"]
    readonly property color bg: seeds[0]
    readonly property color fg: seeds[1]
    readonly property color accent: seeds[2]
    readonly property color critical: seeds[3]
    readonly property color amber: seeds[4]
    FileView {
        id: file
        path: Quickshell.shellPath("assets/terminal-palettes.json")
        onLoaded: root.profiles = JSON.parse(file.text())
    }
    onSeedsChanged: if (Settings.loaded) Themes.pushSoon()
}
