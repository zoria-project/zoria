pragma Singleton
// FetchLogo.qml: the fetch's logo follows the preset. integrations/fastfetch/logos/logos.json names a logo and its
// colours for each preset (a sub-preset not named there takes its head's). The logo is written, in the preset's own
// colours, to ~/.cache/revish/fetch-logo.txt, which integrations/fastfetch/config.jsonc prints (falling back to the
// hare without it). On, a copy of that config goes beside it (fetch.jsonc), and fish's fastfetch (conf.d/zoria.fish)
// runs with it, even when you have a fastfetch config of your own. Off (config.presetFetch), both files go: your own
// ~/.config/fastfetch is used as it is (or the hare without one). Your own config is never touched either way.
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root
    // A test session (REVISH_TEST) writes only where its test points it: else every private shell of a test run would
    // put its own preset's logo over the real one in your home.
    readonly property string target: Quickshell.env("REVISH_FETCH_LOGO")
        || (Quickshell.env("REVISH_TEST") === "1" ? "" : Quickshell.env("HOME") + "/.cache/revish/fetch-logo.txt")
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
    property bool cleared: false
    readonly property string configTarget: target.slice(0, target.lastIndexOf("/")) + "/fetch.jsonc"      // fish's fastfetch takes it while it is there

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
        if (target === "") return
        if (!Config.presetFetch || !entry || logoFile.path === "" || !logoFile.loaded) {
            // also once after a start: files from a run that had it on must not outlive it
            if (written !== "" || !cleared) { Quickshell.execDetached(["rm", "-f", target, configTarget]); written = ""; cleared = true }
            return
        }
        if (configSource.loaded && written === "") put(configTarget, configSource.text())
        const text = render(logoFile.text(), entry.colors)
        if (text === written) return
        put(target, text)
        written = text
    }
    // colours settle a moment after a preset is applied
    Timer { id: soon; interval: 400; onTriggered: root.write() }
    Component.onCompleted: if (target !== "") Quickshell.execDetached(["mkdir", "-p", target.slice(0, target.lastIndexOf("/"))])      // the folder, before the first write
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
    // A whole new file each time, put in place at once. (A FileView would not write a file again after something else
    // removed it when the text is what it last wrote: off and on again left no fetch.)
    function put(path, text) {
        Quickshell.execDetached(["sh", "-c", 'printf %s "$1" > "$2.tmp" && mv -f "$2.tmp" "$2"', "sh", text, path])
    }
    FileView {
        id: configSource
        property bool loaded: false
        path: Quickshell.shellPath("integrations/fastfetch/config.jsonc")
        onLoaded: { loaded = true; root.written = ""; root.writeSoon() }
    }
}
