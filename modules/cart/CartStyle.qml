// CartStyle.qml — CART's type: a thin sans for the words (read from across a room), the Nerd Font for the signs.
pragma Singleton
import QtQuick
import Quickshell
import qs.config

Singleton {
    // Inter when it is there; Qt falls back to the system's sans otherwise (never to the shell's monospace)
    readonly property string face: Qt.fontFamilies().indexOf("Inter") >= 0 ? "Inter"
        : Qt.fontFamilies().indexOf("Cantarell") >= 0 ? "Cantarell" : "sans-serif"
    readonly property string glyphs: Qt.fontFamilies().indexOf("Iosevka Nerd Font") >= 0 ? "Iosevka Nerd Font" : Theme.font
    function g(cp) { return String.fromCodePoint(cp) }
    readonly property string gGamepad: g(0xF0296)
    readonly property string gMusic: g(0xF0387)
    readonly property string gVideo: g(0xF0567)
    readonly property string gPicture: g(0xF02E9)
    readonly property string gApps: g(0xF003B)
    readonly property string gCog: g(0xF0493)
    readonly property string gDesktop: g(0xF01C4)
    readonly property string gDownload: g(0xF01DA)
    readonly property string gSteam: g(0xF04D3)
    readonly property string gPlay: g(0xF040A)
    readonly property string gPause: g(0xF03E4)
    readonly property string gNext: g(0xF04AD)
    readonly property string gPrev: g(0xF04AE)
    readonly property string gMovie: g(0xF0381)
    readonly property string gVolUp: g(0xF057E)
    readonly property string gVolDown: g(0xF057F)
    readonly property string gMute: g(0xF0581)
    readonly property string gBell: g(0xF009B)
    readonly property string gBolt: g(0xF140B)
    readonly property string gTune: g(0xF062E)
}
