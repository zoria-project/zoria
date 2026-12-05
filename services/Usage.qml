// Usage.qml — what you actually launch. The launcher ranks by this ("frecency": how often,
// how recently), so the third letter of a name stops mattering after a few days of use.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: root

    property var hits: ({})        // id -> { n: times, last: epoch ms }
    property bool loaded: false

    function bump(id) {
        if (!id) return
        const h = Object.assign({}, hits)
        const e = h[id] || { n: 0, last: 0 }
        h[id] = { n: e.n + 1, last: Date.now() }
        hits = h
        saveTimer.restart()
    }
    // 0 for something never used, ~1 for a daily habit, more for a heavy one
    function score(id) {
        const e = hits[id]
        if (!e) return 0
        const days = Math.max(0, (Date.now() - e.last) / 86400000)
        return e.n / (1 + days / 7)
    }
    function forget(id) {
        const h = Object.assign({}, hits)
        delete h[id]
        hits = h
        saveTimer.restart()
    }
    function clear() { hits = ({}); saveTimer.restart() }

    Timer {
        id: saveTimer
        interval: 1500
        onTriggered: if (root.loaded) file.setText(JSON.stringify(root.hits) + "\n")
    }
    FileView {
        id: file
        path: Quickshell.statePath("usage.json")
        printErrors: false
        onLoaded: {
            try {
                root.hits = JSON.parse(file.text()) || ({})
            } catch (e) {
                root.hits = ({})
            }
            root.loaded = true
        }
        onLoadFailed: root.loaded = true
    }
}
