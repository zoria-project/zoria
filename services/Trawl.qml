// Trawl.qml — what TRAWL, the web browser, has for the words in the launcher: its open tabs and its bookmarks, never a
// private window's and never the history (the user, 2026-12-22; its src/find.hpp). A running TRAWL answers on its socket within a key's time. When
// none runs, its program reads the bookmarks; that takes a fifth of a second, so it waits until the typing pauses.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: root
    property var found: []              // [{ kind: "tab" | "bookmark", title, url, host }]
    property string words: ""
    property var ear: null              // the socket, while the launcher asks
    readonly property string socket: (Quickshell.env("XDG_RUNTIME_DIR") || "") + "/dragnet.find.sock"
    property bool absent: false         // no TRAWL answered since the launcher was opened

    function go(url) { Panels.run("web", ["--go", url]) }
    // "" when there is nothing to ask, and when the launcher closes
    function look(text) {
        const q = String(text || "").trim()
        if (q === words) return
        words = q
        pause.stop()
        if (q.length < 2) {
            found = []
            if (q === "") { absent = false; drop() }
        } else if (absent) pause.start()
        else if (!ear) there.running = true
        else if (ear.connected) ear.ask()
    }
    function drop() { if (ear) { const old = ear; ear = null; old.destroy() } }
    function alone() { absent = true; if (words.length >= 2) pause.start() }
    function take(text) {
        try {
            const a = JSON.parse(text)
            if (a.words === words) found = a.found.filter(t => t.kind === "tab" || t.kind === "bookmark")
        } catch (e) { found = [] }
    }

    Component {
        id: line
        Socket {
            id: wire
            function ask() { write(JSON.stringify({ words: root.words }) + "\n"); flush() }
            path: root.socket
            connected: true
            parser: SplitParser { onRead: text => root.take(text) }
            onConnectedChanged: if (connected) ask(); else if (root.ear === wire) Qt.callLater(gone)
            onError: Qt.callLater(gone)
            function gone() {
                if (root.ear !== wire) return
                root.drop()
                root.alone()
            }
        }
    }
    Process {                           // is there one to talk to: a socket that is not there would be a line in the log each time
        id: there
        command: ["test", "-S", root.socket]
        onExited: code => {
            if (root.words === "" || root.ear) return
            if (code === 0) root.ear = line.createObject(root); else root.alone()
        }
    }
    Timer { id: pause; interval: 220; onTriggered: if (!reader.running) { reader.asked = root.words; reader.running = true } }
    Process {
        id: reader
        property string asked: ""
        // not through app.sh: a TRAWL that is not built or was left out is no news while typing
        command: ["sh", "-c", '[ -x "$0" ] && exec timeout 3 "$0" --find "$1"', Quickshell.shellPath("bin/zoria-dragnet"), asked]
        stdout: StdioCollector { onStreamFinished: if (text !== "") root.take(text) }
        onExited: if (root.absent && root.words.length >= 2 && root.words !== asked) pause.restart()
    }
}
