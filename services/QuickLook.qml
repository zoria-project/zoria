// QuickLook.qml — the quick look (ROADMAP 29): an instant preview of a file, closed again with Space or Escape, nothing
// opened in an application. scripts/quicklook.sh says what the file is and makes what is shown (a PDF's page, a video's
// frame); modules/quicklook/QuickLookWindow.qml draws it. A video does not play until asked (P): a preview makes no sound.
// (No curly brace above the pragma: Quickshell stops looking for it at the first one.)
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: root
    property string path: ""               // what is shown; "" when closed
    property bool shown: false
    property bool loading: false
    property var info: ({})                // {kind, mime, size, name, pages, page, duration, preview, text}
    readonly property string kind: info.kind || ""

    function expand(p) { return String(p).replace(/^~(?=\/|$)/, Quickshell.env("HOME") || "~") }
    function open(p) {
        const full = expand(p)
        if (full === "" ) return
        if (shown && full === path) { close(); return }           // the same key on the same file puts it away
        path = full
        info = ({})
        shown = true
        probeFor(1)
    }
    function close() { shown = false; path = ""; info = ({}); loading = false }
    function urlOf(p) { return p ? "file://" + String(p).split("/").map(encodeURIComponent).join("/") : "" }      // #, ? and % are letters of a name
    function toggle(p) { if (shown) close(); else open(p) }
    function turn(delta) {                 // a PDF's pages
        if (kind !== "pdf" || loading) return
        const want = Math.max(1, Math.min(info.pages || 1, (info.page || 1) + delta))
        if (want !== info.page) probeFor(want)
    }
    function openOutside() { const p = path; close(); if (p !== "") Quickshell.execDetached(["xdg-open", p]) }
    function probeFor(page) {
        loading = true
        if (asked) asked.running = false
        asked = probeComp.createObject(root, { command: ["sh", Quickshell.shellPath("scripts/quicklook.sh"), "--probe", path, String(page)] })
    }
    property var asked: null               // the newest question; what an older one still says is not for this file
    Component {
        id: probeComp
        Process {
            id: probe
            running: true
            stdout: StdioCollector {
                onStreamFinished: {
                    if (probe !== root.asked || !root.shown) return
                    try { root.info = JSON.parse(text) } catch (e) { root.info = ({ kind: "other", name: root.path.split("/").pop(), size: 0, mime: "?" }) }
                    root.loading = false
                }
            }
            onExited: { if (root.asked === probe) root.asked = null; destroy(1000) }
        }
    }
    function sizeText(n) { return n >= 1073741824 ? (n / 1073741824).toFixed(1) + " GB" : n >= 1048576 ? (n / 1048576).toFixed(1) + " MB" : n >= 1024 ? Math.round(n / 1024) + " kB" : n + " B" }
    function timeText(s) { const h = Math.floor(s / 3600), m = Math.floor(s % 3600 / 60), ss = Math.floor(s % 60); return (h > 0 ? h + ":" + String(m).padStart(2, "0") : String(m)) + ":" + String(ss).padStart(2, "0") }
}
