// Soundtrack.qml — ŚCIEŻKA DŹWIĘKOWA: what you listen to while working in which app.
//
// Every few seconds, while something is playing and a window has focus, the pair
// (window class → album/artist) gets a few more seconds on its clock. Later, when you open
// that app and nothing is playing, the shell can offer to put the usual record back on.
// Everything stays local, in soundtrack.json in the shell's state directory.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: root

    // { "<app class>": { "<artist — album>": { seconds, uri, artist, album, player, last } } }
    property var stats: ({})
    property bool loaded: false
    readonly property int tickSeconds: 15

    readonly property string app: {
        const id = Windows.activeId
        const own = Compositor.nativeSession && id ? Windows.windows.find(w => w.id === id) : null
        const cls = own ? String(own.cls || "") : id ? (Windows.classes[id] || "") : ""
        return cls && Windows.ignored.indexOf(cls) < 0 ? cls : ""
    }

    function albumKey(p) {
        const artist = p.trackArtist || ""
        const album = p.trackAlbum || p.trackTitle || ""
        return (artist && album) ? artist + " — " + album : (artist || album)
    }

    function note() {
        const p = Media.active
        if (!p || !p.isPlaying || app === "") return
        const key = albumKey(p)
        if (key === "") return
        const s = Object.assign({}, stats)
        const forApp = Object.assign({}, s[app] || {})
        const e = Object.assign({ seconds: 0 }, forApp[key] || {})
        e.seconds += tickSeconds
        e.artist = p.trackArtist || ""
        e.album = p.trackAlbum || ""
        e.player = p.identity || p.dbusName || ""
        e.uri = (p.metadata && (p.metadata["xesam:url"] || "")) || e.uri || ""
        e.last = Date.now()
        forApp[key] = e
        s[app] = forApp
        stats = s
        saveTimer.restart()
    }

    // the album you usually play in this app: mostly time, a little recency
    function best(appName) {
        const forApp = stats[appName]
        if (!forApp) return null
        let top = null
        for (const key in forApp) {
            const e = forApp[key]
            const days = Math.max(0, (Date.now() - (e.last || 0)) / 86400000)
            const score = e.seconds / (1 + days / 30)
            if (!top || score > top.score) top = Object.assign({ key: key, score: score }, e)
        }
        return top && top.seconds >= 60 ? top : null       // one accidental minute is not a habit
    }

    readonly property var suggestion: app !== "" && !Media.playing ? best(app) : null

    function play(entry) {
        if (!entry) return
        const uri = entry.uri || ""
        if (uri === "") {
            Quickshell.execDetached(["notify-send", "-a", "ZORIA", "SOUNDTRACK",
                entry.key + " — no link saved for this one, open it in " + (entry.player || "your player")])
            return
        }
        if (Media.active && Media.active.canControl && Media.active.supportedUriSchemes.length > 0)
            Media.active.openUri(uri)
        else
            Quickshell.execDetached(["xdg-open", uri])
    }

    function forget(appName, key) {
        const s = Object.assign({}, stats)
        if (s[appName]) {
            const forApp = Object.assign({}, s[appName])
            delete forApp[key]
            s[appName] = forApp
            stats = s
            saveTimer.restart()
        }
    }
    function clearAll() {
        stats = ({})
        saveTimer.restart()
    }

    Timer {
        interval: root.tickSeconds * 1000
        repeat: true
        running: Media.playing
        onTriggered: root.note()
    }
    Timer { id: saveTimer; interval: 5000; onTriggered: root.save() }

    function save() {
        if (loaded) file.setText(JSON.stringify(stats) + "\n")
    }

    FileView {
        id: file
        path: Quickshell.statePath("soundtrack.json")
        printErrors: false
        onLoaded: {
            try {
                root.stats = JSON.parse(file.text()) || ({})
            } catch (e) {
                root.stats = ({})
            }
            root.loaded = true
        }
        onLoadFailed: root.loaded = true
    }
}
