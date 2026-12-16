// Cart.qml — CART: the desktop as a couch screen, for a gamepad and a television (ROADMAP Open work 7.5).
//
// Next to GAME (frames) and SEANS (watching), CART is about where you sit: one full-screen surface in large thin type,
// read from across the room and walked with a D-pad. Pivots run along the top (home, games, music, video, pictures,
// apps, settings); each holds tiles. This service keeps the state the window draws (modules/cart/Cart.qml) and the
// lists it shows: the Steam library (modules/cart/steam.py), the newest pictures and videos, the player's queue
// (modules/cart/queue.py). A controller is read while CART is open (modules/cart/pad.py, python-evdev).
//
// Leaving CART changes nothing it did not change: it only ever turns GAME or SEANS on when you pick their tiles.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    property bool active: false
    readonly property var pivots: ["home", "games", "music", "video", "pictures", "apps", "settings"]
    property int pivot: 0
    readonly property string pivotName: pivots[pivot]
    property string pad: ""              // the controller's name, while one is plugged in
    property bool padMissing: false      // python-evdev is not there: the keys only
    property string focusKey: ""         // the focused tile (the window keeps it here, for the IPC and the tests)
    property var remembered: ({})        // pivot -> the tile last focused there
    // a word from the keys or the pad, for the window to act on (it knows what is focused)
    signal command(string word)

    function open() { if (!active) { pivot = 0; focusKey = ""; remembered = ({}); active = true; refresh() } }
    function close() { active = false }
    function toggle() { if (active) close(); else open() }
    function setPivot(p) {
        const i = typeof p === "number" ? p : pivots.indexOf(String(p))
        if (i < 0 || i >= pivots.length) return false
        if (i === pivot) return true
        const m = remembered; m[pivots[pivot]] = focusKey; remembered = m
        focusKey = remembered[pivots[i]] || ""
        pivot = i
        if (pivots[i] === "music") readQueue()
        return true
    }
    function step(by) { setPivot((pivot + by + pivots.length) % pivots.length) }
    function send(word) { if (active) command(String(word)) }

    // ---- the Steam library: [{ appid, name, last, tall, wide }], the most recently played first
    property var games: []
    property bool gamesLoaded: false
    readonly property var lastGame: games.length && games[0].last > 0 ? games[0] : null
    function play(g) {
        if (!g || !g.appid) return
        Quickshell.execDetached(["steam", "steam://rungameid/" + g.appid])
        close()
    }
    function bigPicture() { Quickshell.execDetached(["steam", "steam://open/bigpicture"]); close() }
    Process {
        id: steamScan
        command: ["python3", Quickshell.shellPath("modules/cart/steam.py")]
        stdout: StdioCollector {
            onStreamFinished: {
                let list = []
                try { list = JSON.parse(text) || [] } catch (e) {}
                root.games = list
                root.gamesLoaded = true
            }
        }
    }

    // ---- the newest pictures and videos in your folders: [{ path, name, when, thumb }] (modules/cart/files.py)
    property var pictures: []
    property var videos: []
    function parseList(text) { try { return JSON.parse(text) || [] } catch (e) { return [] } }
    Process {
        id: picScan
        command: ["python3", Quickshell.shellPath("modules/cart/files.py"), "pictures"]
        stdout: StdioCollector { onStreamFinished: root.pictures = root.parseList(text) }
    }
    Process {
        id: vidScan
        command: ["python3", Quickshell.shellPath("modules/cart/files.py"), "videos"]
        stdout: StdioCollector { onStreamFinished: root.videos = root.parseList(text) }
    }
    function openFile(path) { Quickshell.execDetached(["xdg-open", String(path)]); close() }

    // ---- the player's queue (MPRIS TrackList): { has, current, tracks: [{ id, title, artist, length }] }
    property var queue: ({ has: false, current: "", tracks: [] })
    function readQueue() {
        const bus = Media.hasPlayer ? String(Media.active.dbusName || "") : ""
        if (bus === "") { queue = ({ has: false, current: "", tracks: [] }); return }
        if (queueProc.running) { queueAgain.bus = bus; return }
        queueProc.command = ["python3", Quickshell.shellPath("modules/cart/queue.py"), bus]
        queueProc.running = true
    }
    function goTo(trackId) {
        const bus = Media.hasPlayer ? String(Media.active.dbusName || "") : ""
        if (bus === "" || !trackId) return
        Quickshell.execDetached(["busctl", "--user", "call", bus, "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.TrackList", "GoTo", "o", String(trackId)])
        queueTimer.restart()
    }
    Process {
        id: queueProc
        stdout: StdioCollector {
            onStreamFinished: {
                let q = null
                try { q = JSON.parse(text) } catch (e) {}
                root.queue = q && q.tracks ? q : ({ has: false, current: "", tracks: [] })
            }
        }
        onExited: if (queueAgain.bus !== "") { queueAgain.bus = ""; Qt.callLater(root.readQueue) }
    }
    QtObject { id: queueAgain; property string bus: "" }
    Connections {
        target: Media
        enabled: root.active
        function onTitleChanged() { queueTimer.restart() }
        function onHasPlayerChanged() { queueTimer.restart() }
    }
    Timer { id: queueTimer; interval: 400; onTriggered: root.readQueue() }

    function refresh() {
        if (!steamScan.running) steamScan.running = true
        if (!picScan.running) picScan.running = true
        if (!vidScan.running) vidScan.running = true
        readQueue()
    }

    // ---- the controller: only while CART is open
    Process {
        id: padProc
        running: root.active
        command: ["python3", Quickshell.shellPath("modules/cart/pad.py")]
        stdout: SplitParser {
            onRead: line => {
                const w = String(line).trim()
                if (w === "nopad") root.padMissing = true
                else if (w.indexOf("pad ") === 0) root.pad = w.slice(4)
                else if (w !== "") root.send(w)
            }
        }
        onRunningChanged: if (!running) root.pad = ""
    }

    // what the tests and the IPC read (shell.qml: target "cart")
    function stateJson() {
        return JSON.stringify({ active, pivot: pivotName, pivots, focus: focusKey, games: games.length,
                                lastGame: lastGame ? lastGame.name : "", pictures: pictures.length, videos: videos.length,
                                queue: queue.tracks.length, queueHas: !!queue.has, playing: Media.playing,
                                title: Media.title, pad, padMissing })
    }
}
