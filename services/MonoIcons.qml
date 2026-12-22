// MonoIcons.qml — for the mono icon style: the masks zoria-imaging mono-icons makes (tools/imaging) for icons that are a full
// plate, so they come out as their picture and not as a block of ink (components/AppIcon.qml uses them).
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root
    // also when the icon theme itself is monochrome: the icons it lacks come from elsewhere in full colour, and tinted
    // like the rest a plate (a square with the picture inside) would be a block of ink
    // and for the sign on GHOST's launcher card (IdentCard.qml), which is drawn in one colour whatever the icon style
    readonly property bool wanted: Config.iconStyle === "mono" || Config.iconThemeMonochrome || Config.launcherScan
    property var masks: ({})
    property string index: ""

    // a mask's file URL for an icon source ("image://icon/<name>" or "file:///.../<name>.svg"), or "" (draw the icon's own silhouette)
    function mask(source) {
        const s = String(source || "")
        if (!wanted || s === "") return ""
        let name = ""
        if (s.indexOf("image://icon/") === 0)
            name = decodeURIComponent(s.slice(13).split("?")[0])
        else if (s.indexOf("file://") === 0) {
            const path = decodeURIComponent(s.split("?")[0].slice(7))
            if (masks[path]) return masks[path]                   // an entry that names its icon by a whole path
            name = path.split("/").pop().replace(/\.(png|svg|xpm)$/i, "")
        }
        else
            return ""
        return masks[name] || ""
    }

    function refresh() { if (wanted && !build.running) build.running = true }
    onWantedChanged: refresh()
    Connections { target: Config; function onShellIconThemeChanged() { root.refresh() } }
    Component.onCompleted: refresh()

    Process {
        id: build
        command: ["nice", "-n", "10", Quickshell.shellPath("bin/zoria-imaging"), "mono-icons", Config.shellIconTheme]
        stdout: StdioCollector { onStreamFinished: { const f = text.trim(); if (f !== "") { root.index = ""; root.index = f } } }
    }
    FileView {
        path: root.index
        printErrors: false
        onLoaded: { try { root.masks = JSON.parse(text()) } catch (e) { root.masks = ({}) } }
    }
}
