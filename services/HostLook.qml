// HostLook.qml — the look a hosted application wears (services/Panels.qml, app.qml; ROADMAP 22). The shell alone reads
// the settings and the presets; an application in a process of its own would start with the built-in defaults. So the
// shell writes down what Config and Theme hold right now, again whenever a setting or the colours change, and the
// application lays those values over its own Config and Theme and follows the file. It never writes a setting itself.
// (No curly brace above the pragma: Quickshell stops looking for it at the first one.)
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root
    readonly property bool hosted: (Quickshell.env("REVISH_APP") || "") !== ""
    readonly property string path: hosted ? (Quickshell.env("REVISH_LOOK") || "") : Quickshell.statePath("look.json")
    property bool applied: !hosted            // an application shows its window once it wears the shell's look
    property int writes: 0
    // the Settings application reads settings.json itself and follows it (services/Settings.qml): the look file only starts it
    readonly property bool selfSet: Quickshell.env("REVISH_APP") === "cfg"

    function plain(v) {
        const t = typeof v
        if (t === "string" || t === "number" || t === "boolean") return v
        if (t !== "object" || v === null) return undefined
        if (v.r !== undefined && v.g !== undefined && v.b !== undefined && v.a !== undefined) return String(v)      // a colour
        if (Array.isArray(v) || Object.getPrototypeOf(v) === Object.prototype) {
            try { return JSON.parse(JSON.stringify(v)) } catch (e) { return undefined }
        }
        return undefined
    }
    function take(o) {
        const out = {}
        for (const k in o) {
            if (k === "objectName" || typeof o[k] === "function") continue
            const v = plain(o[k])
            if (v !== undefined) out[k] = v
        }
        return out
    }
    function lay(o, values) {
        for (const k in values) {
            try { if (JSON.stringify(plain(o[k])) !== JSON.stringify(values[k])) o[k] = values[k] } catch (e) {}     // a read-only one stays
        }
    }

    // ---- the shell: write now (before an application starts) or soon (after a change)
    function write() {
        if (hosted) return
        file.setText(JSON.stringify({ config: take(Config), theme: take(Theme) }) + "\n")
        writes++
    }
    function writeNow() { write(); file.waitForJob() }
    function changed() { if (!hosted && writes > 0) later.restart() }
    Timer { id: later; interval: 250; onTriggered: root.write() }

    FileView {
        id: file
        path: root.path
        printErrors: false
        watchChanges: root.hosted
        onFileChanged: reload()
        onLoaded: {
            if (!root.hosted) return
            if (root.applied && root.selfSet) return
            try {
                const o = JSON.parse(file.text())
                root.lay(Config, o.config || {})
                root.lay(Theme, o.theme || {})
            } catch (e) {}
            root.applied = true
        }
        onLoadFailed: root.applied = true
    }
}
