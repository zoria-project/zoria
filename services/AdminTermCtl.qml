// AdminTermCtl.qml — the alacritty window of the admin panel shells (see AdminTerm.qml).
import QtQuick
import Quickshell
import Quickshell.Io

QtObject {
    id: term
    required property var owner
    required property string name
    property bool shown: false
    property rect geom: Qt.rect(0, 0, 0, 0)
    property bool wantFocus: false
    property string status: ""          // "", "starting", "ready", "failed"

    // rect in global logical coordinates
    function show(rect, giveFocus) {
        if (!term.owner.available || rect.width < 40 || rect.height < 30) return
        geom = rect
        if (giveFocus) wantFocus = true
        if (shown && status === "ready") { term.moveThrottle.restart(); if (giveFocus) { wantFocus = false; focus() } return }
        shown = true
        term.placeDebounce.restart()
    }
    // cheap geometry update while a splitter is dragged; a full place follows on release
    function move(rect) {
        if (!shown) return
        geom = rect
        if (!term.moveThrottle.running) term.moveThrottle.start()
    }
    function settle() { if (shown) term.placeDebounce.restart() }
    function hide() {
        term.placeDebounce.stop()
        term.moveThrottle.stop()
        if (!shown) return
        shown = false
        status = ""
        Quickshell.execDetached(term.owner.script(["hide", name]))
    }
    function focus() { if (shown) Quickshell.execDetached(term.owner.script(["focus", name])) }

    function argsFor(verb) {
        return [verb, name, String(Math.round(geom.x)), String(Math.round(geom.y)),
                String(Math.round(geom.width)), String(Math.round(geom.height))]
    }

    property Timer placeDebounce: Timer {
        interval: 80
        onTriggered: {
            if (!term.shown) return
            if (term.placeProc.running) { restart(); return }
            term.status = "starting"
            term.placeProc.command = term.owner.script(term.argsFor("place").concat([term.wantFocus ? "1" : "0", term.owner.session]))
            term.wantFocus = false
            term.placeProc.running = true
        }
    }
    property Timer moveThrottle: Timer {
        interval: 110
        onTriggered: {
            if (!term.shown || term.placeProc.running) return
            Quickshell.execDetached(term.owner.script(term.argsFor("move")))
        }
    }
    property Process placeProc: Process {
        stdout: StdioCollector {
            onStreamFinished: {
                term.status = text.indexOf("PLACED") >= 0 ? "ready" : "failed"
                // the panel may have closed while alacritty was starting
                if (!term.shown) Quickshell.execDetached(term.owner.script(["hide", term.name]))
            }
        }
    }
}
