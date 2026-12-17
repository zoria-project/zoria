pragma Singleton
// FetchLogo.qml: the fetch's logo follows the preset. integrations/fastfetch/logos/logos.json names a logo and its
// colours for each preset (a sub-preset not named there takes its head's). The logo is written, in the preset's own
// colours, to ~/.cache/revish/fetch-logo.txt, which integrations/fastfetch/config.jsonc prints (falling back to the
// hare without it). Off (config.presetFetch), the file goes and the hare is back. Your own ~/.config/fastfetch is
// never touched: with one, this file is simply unused.
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root
    readonly property string target: Quickshell.env("REVISH_FETCH_LOGO") || Quickshell.env("HOME") + "/.cache/revish/fetch-logo.txt"     // the tests point it elsewhere
    property var table: ({})
    // the preset whose logo is shown: the one named in the table, else its head's
    readonly property string preset: Config.presetName
    readonly property var entry: {
        const logos = table.logos || {}
        if (logos[preset]) return logos[preset]
        const p = (Settings.builtinPresets || []).find(x => x.name === preset)
        return p && p.variantOf && logos[p.variantOf] ? logos[p.variantOf] : null
    }
    property string written: ""

    function rgb(c) { return Math.round(c.r * 255) + ";" + Math.round(c.g * 255) + ";" + Math.round(c.b * 255) }
    function ink(name) {
        const named = { accent: Theme.accent, fg: Theme.fg, fgDim: Theme.fgDim, amber: Theme.amber, critical: Theme.critical, line: Theme.line }
        return "\x1b[38;2;" + rgb(named[name] !== undefined ? named[name] : Qt.color(name)) + "m"
    }
    function render(text, colors) {
        return text.split("\n").filter((l, i, all) => l !== "" || i < all.length - 1)
            .map(l => l.replace(/\$(\d)/g, (m, n) => ink((colors || {})[n] || "fg")) + "\x1b[0m").join("\n") + "\n"
    }
    function write() {
        if (!Config.presetFetch || !entry || logoFile.path === "" || !logoFile.loaded) {
            if (written !== "") { Quickshell.execDetached(["rm", "-f", target]); written = "" }
            return
        }
        const text = render(logoFile.text(), entry.colors)
        if (text === written) return
        outFile.setText(text)
        written = text
    }
    // colours settle a moment after a preset is applied
    Timer { id: soon; interval: 400; onTriggered: root.write() }
    Component.onCompleted: Quickshell.execDetached(["mkdir", "-p", target.slice(0, target.lastIndexOf("/"))])      // the folder, before the first write
    function writeSoon() { soon.restart() }
    onEntryChanged: writeSoon()
    Connections { target: Config; function onPresetFetchChanged() { root.writeSoon() } }
    Connections { target: Theme; function onAccentChanged() { root.writeSoon() } function onFgChanged() { root.writeSoon() } }

    FileView {
        id: tableFile
        path: Quickshell.shellPath("integrations/fastfetch/logos/logos.json")
        onLoaded: root.table = JSON.parse(tableFile.text())
    }
    FileView {
        id: logoFile
        property bool loaded: false
        path: root.entry ? Quickshell.shellPath("integrations/fastfetch/logos/" + root.entry.file) : ""
        onPathChanged: loaded = false
        onLoaded: { loaded = true; root.writeSoon() }
    }
    FileView { id: outFile; path: root.target; atomicWrites: true; printErrors: false }      // only ever written
}
