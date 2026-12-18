// Cart.qml — CART: the desktop as a couch screen, for a gamepad and a television (ROADMAP Open work 7.5).
//
// Next to GAME (frames) and SEANS (watching), CART is about where you sit: one full-screen surface in large thin type,
// read from across the room and walked with a D-pad. Pivots run along the top (home, games, music, video, pictures,
// apps, settings); each holds tiles. This service keeps the state the window draws (modules/cart/Cart.qml) and the
// lists it shows: the Steam library (modules/cart/steam.py), the newest pictures and videos, the player's queue
// (modules/cart/queue.py). A controller is read while CART is open (modules/cart/pad.py, python-evdev).
//
// Leaving CART changes nothing it did not change: it only ever turns GAME or SEANS on when you pick their tiles.
//
// Open work 7.7 (CART as the default interface): one source of moves when Steam also turns the pad into keys (key()),
// a search under Y across games, apps and files with a keyboard on screen (modules/cart/CartKeyboard.qml), video
// thumbnails made in the background (modules/cart/thumbs.py), games in gamescope (steam.py command, the "7.7 cart"
// block of config/Config.qml), a quick menu at the side (volume, brightness, performance profile, sleep, leave) and
// sleep from the guide button in a session that starts in CART.
pragma Singleton
import QtQuick
import QtMultimedia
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

    function open() {
        if (active) return
        viewing = null; pivot = 0; focusKey = ""; remembered = ({}); searching = false; typing = false; side = ""; hint = ""
        active = true; refresh()
    }
    function close() { active = false; searching = false; typing = false; side = "" }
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
    // A game starts through `steam.py command`, which builds the command line: gamescope round Steam when the game (or
    // the default) asks for it and gamescope is there, else plain Steam, with a hint saying why (the line at the bottom).
    // REVISH_CART_DRYRUN=1 (the tests): the command is only remembered (lastLaunch), nothing starts.
    readonly property bool dryRun: Quickshell.env("REVISH_CART_DRYRUN") === "1"
    // a test session (REVISH_TEST=1, as tests/wsession.py sets it) never makes a sound: CART's own player and
    // the viewer play muted, whatever the files hold (they would reach the real speakers through the user's PipeWire)
    readonly property bool silent: Quickshell.env("REVISH_TEST") === "1"
    property var lastLaunch: []
    property string lastAction: ""
    property string hint: ""
    function say(text) { hint = String(text); hintTimer.restart() }
    Timer { id: hintTimer; interval: 6000; onTriggered: root.hint = "" }
    function gameOpts(appid) {
        const own = (Config.cartGamescopeGames || {})[String(appid)] || {}
        return { on: own.on !== undefined ? !!own.on : Config.cartGamescope, full: own.full !== undefined ? !!own.full : Config.cartGamescopeFull,
                 scale: own.scale || Config.cartGamescopeScale || "fit", fps: own.fps !== undefined ? Number(own.fps) : Config.cartGamescopeFps,
                 own: Object.keys(own).length > 0 }
    }
    function setGameOpt(appid, k, v) {
        const m = Object.assign({}, Config.cartGamescopeGames || {})
        const g = Object.assign({}, m[String(appid)] || {})
        g[k] = v
        m[String(appid)] = g
        Settings.setConfig("cartGamescopeGames", m)
    }
    function resetGameOpts(appid) {
        const m = Object.assign({}, Config.cartGamescopeGames || {})
        delete m[String(appid)]
        Settings.setConfig("cartGamescopeGames", m)
    }
    function play(g) {
        if (!g || !g.appid || launchProc.running) return
        const o = gameOpts(g.appid)
        const scr = Ui.targetScreen || Quickshell.screens[0]
        const dpr = scr && scr.devicePixelRatio ? scr.devicePixelRatio : 1
        launchProc.command = ["python3", Quickshell.shellPath("modules/cart/steam.py"), "command", String(g.appid),
            JSON.stringify({ gamescope: o.on, full: o.full, scale: o.scale, fps: o.fps,
                             width: scr ? Math.round(scr.width * dpr) : 0, height: scr ? Math.round(scr.height * dpr) : 0 })]
        launchProc.running = true
    }
    Process {
        id: launchProc
        stdout: StdioCollector {
            onStreamFinished: {
                let r = null
                try { r = JSON.parse(text) } catch (e) {}
                if (!r || !r.argv || !r.argv.length) { root.say("the game could not be started"); return }
                root.lastLaunch = r.argv
                if (!root.dryRun) Quickshell.execDetached(r.argv)
                if (r.hint) { root.say(r.hint); leaveLater.restart() }       // the hint stays a moment, then CART goes
                else root.close()
            }
        }
    }
    Timer { id: leaveLater; interval: 4000; onTriggered: root.close() }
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
        stdout: StdioCollector { onStreamFinished: { root.videos = root.parseList(text); root.makeThumbs() } }
    }
    // ---- video thumbnails, made when none exist (thumbs.py: ffmpegthumbnailer or ffmpeg, into the freedesktop cache),
    // in the background; each one lands on its tile as it is done
    property int thumbsMade: 0
    function makeThumbs() {
        if (thumbProc.running) return
        const missing = videos.filter(v => !v.thumb).map(v => v.path)
        if (!missing.length) return
        thumbProc.command = ["python3", Quickshell.shellPath("modules/cart/thumbs.py")].concat(missing)
        thumbProc.running = true
    }
    function gotThumb(line) {
        let r = null
        try { r = JSON.parse(line) } catch (e) { return }
        if (!r || !r.thumb) return
        const put = list => list.map(v => v.path === r.path ? Object.assign({}, v, { thumb: r.thumb }) : v)
        videos = put(videos)
        fileHits = put(fileHits)
        thumbsMade++
    }
    Process {
        id: thumbProc
        stdout: SplitParser { onRead: line => root.gotThumb(line) }
    }
    // ---- your music, played by CART itself when no other player is there (the music pivot): the Music folder in
    // folder order, an album's tracks together; one track after another. While it has a track it is an MPRIS player
    // too (modules/cart/mpris.py), so the bar, the media popup, the media keys and playerctl see and steer it, and
    // leaving CART keeps it playing (config.cartMusicKeeps; off, or without PyGObject, it stops when CART is left).
    // "Another player" below is always Media.other, which leaves CART's own face out: CART must not pause itself.
    property var music: []
    Process {
        id: musicScan
        command: ["python3", Quickshell.shellPath("modules/cart/files.py"), "music"]
        stdout: StdioCollector { onStreamFinished: root.music = root.parseList(text) }
    }
    property int localIndex: -1
    readonly property var localTrack: localIndex >= 0 && localIndex < music.length ? music[localIndex] : null
    readonly property bool localPlaying: localPlayer.playbackState === MediaPlayer.PlayingState
    readonly property bool localMode: localTrack !== null || Media.other === null    // the music pivot shows CART's own player
    readonly property real localPos: localPlayer.position
    readonly property real localLen: localPlayer.duration
    function playLocal(i) {
        if (music.length === 0) return
        localIndex = (i + music.length) % music.length
        localPlayer.source = "file://" + music[localIndex].path
        if (Media.otherPlaying) Media.toggle(Media.other)
        localPlayer.play()
    }
    // X: play or pause. Something playing is paused; CART's own track goes on; a player holding a paused track resumes;
    // else CART plays its own music from the start (a player with nothing to play, a browser or a chat app, is left be).
    function playToggle() {
        if (localPlaying) { localPlayer.pause(); return }
        if (Media.otherPlaying) { Media.toggle(Media.other); return }
        if (localIndex >= 0) { localPlay(); return }
        if (Media.other && String(Media.other.trackTitle || "") !== "") { Media.toggle(Media.other); return }
        if (music.length) { playLocal(0); return }
        if (Media.other) Media.toggle(Media.other)
    }
    readonly property bool anyPlaying: localPlaying || Media.otherPlaying
    function localToggle() {
        if (localIndex < 0) { playLocal(0); return }
        if (localPlaying) localPlayer.pause(); else localPlay()
    }
    function localPlay() {
        if (localIndex < 0) { playLocal(0); return }
        if (Media.otherPlaying) Media.toggle(Media.other)
        localPlayer.play()
    }
    function localStep(d) { if (localIndex < 0) playLocal(0); else playLocal(localIndex + d) }
    function localPause() { if (localPlaying) localPlayer.pause() }
    function localStop() { localPlayer.stop(); localPlayer.source = ""; localIndex = -1 }
    MediaPlayer {
        id: localPlayer
        audioOutput: AudioOutput { volume: 0.8; muted: root.silent }
        onMediaStatusChanged: if (mediaStatus === MediaPlayer.EndOfMedia && root.localIndex < root.music.length - 1) root.playLocal(root.localIndex + 1)
        onPlaybackStateChanged: root.mprisSoon()
        onDurationChanged: root.mprisSoon()
        onMetaDataChanged: root.mprisSoon()
    }
    // leaving CART: the music goes on when it can be steered from outside (its MPRIS face), else it stops
    readonly property bool keepsMusic: Config.cartMusicKeeps && !mprisMissing
    onActiveChanged: if (!active && !keepsMusic) localStop()

    // ---- CART's player as an MPRIS player (modules/cart/mpris.py): up while it has a track, gone after stop
    property string mprisName: ""        // its bus name, once it is up
    property bool mprisMissing: false    // PyGObject or the session bus is not there: no face, the music stops on leaving
    property bool mprisSeeked: false
    onLocalIndexChanged: mprisSoon()
    function mprisSoon() { mprisWait.restart() }
    Timer { id: mprisWait; interval: 60; onTriggered: root.mprisSend() }
    Timer { interval: 5000; repeat: true; running: root.localPlaying && root.mprisName !== ""; onTriggered: root.mprisSend() }
    function meta(key) {
        try { return String(localPlayer.metaData.stringValue(key) || "") } catch (e) { return "" }
    }
    function mprisSend() {
        if (!mprisProc.running || !localTrack) return
        const st = localPlayer.playbackState
        const artist = meta(MediaMetaData.ContributingArtist) || meta(MediaMetaData.AlbumArtist)
        mprisProc.write(JSON.stringify({
            title: meta(MediaMetaData.Title) || String(localTrack.name || ""), artist,
            album: meta(MediaMetaData.AlbumTitle) || String(localTrack.album || ""), path: String(localTrack.path || ""),
            length: Math.round(Math.max(0, localPlayer.duration) * 1000), position: Math.round(Math.max(0, localPlayer.position) * 1000),
            status: st === MediaPlayer.PlayingState ? "Playing" : st === MediaPlayer.PausedState ? "Paused" : "Stopped",
            canNext: localIndex < music.length - 1, canPrevious: music.length > 1, seeked: mprisSeeked }) + "\n")
        mprisSeeked = false
    }
    function localSeek(ms) {
        if (!localTrack) return
        localPlayer.position = Math.max(0, Math.min(localPlayer.duration > 0 ? localPlayer.duration : ms, ms))
        mprisSeeked = true
        mprisSoon()
    }
    function mprisLine(w) {
        if (w === "nompris") { mprisMissing = true; if (!active) localStop(); return }
        if (w.indexOf("ready ") === 0) { mprisName = w.slice(6); return }
        if (w.indexOf("seek ") === 0) { localSeek(localPlayer.position + Number(w.slice(5)) / 1000); return }
        if (w.indexOf("setpos ") === 0) { localSeek(Number(w.slice(7)) / 1000); return }
        switch (w) {
        case "play": if (!localPlaying) localPlay(); break
        case "pause": localPause(); break
        case "toggle": localToggle(); break
        case "stop": localStop(); break
        case "next": if (localIndex < music.length - 1) localStep(1); break
        case "previous": localStep(-1); break
        case "raise": open(); break
        }
    }
    Process {
        id: mprisProc
        running: root.localTrack !== null && !root.mprisMissing
        stdinEnabled: true
        command: ["python3", Quickshell.shellPath("modules/cart/mpris.py")]
        stdout: SplitParser { onRead: line => root.mprisLine(String(line).trim()) }
        onStarted: root.mprisSend()
        onRunningChanged: if (!running) root.mprisName = ""
    }

    function openFile(path) { Quickshell.execDetached(["xdg-open", String(path)]); close() }      // Y in the viewer: in your own application
    // ---- the viewer: a video or a picture shown inside CART (modules/cart/CartViewer.qml), not in another application
    property var viewing: null                 // { kind: "video" | "picture", index }
    readonly property var viewList: viewing ? (viewing.list ? viewing.list : viewing.kind === "video" ? videos : pictures) : []
    readonly property var viewItem: viewing && viewing.index >= 0 && viewing.index < viewList.length ? viewList[viewing.index] : null
    property string viewState: ""              // the viewer says: playing, paused, ended, error
    function view(kind, index) { viewState = ""; viewing = ({ kind: kind, index: index }) }
    function viewStep(d) {
        if (!viewing || viewList.length === 0) return
        viewing = ({ kind: viewing.kind, index: (viewing.index + d + viewList.length) % viewList.length, list: viewing.list })
    }
    function endView() { viewing = null; viewState = "" }

    // ---- the player's queue (MPRIS TrackList): { has, current, tracks: [{ id, title, artist, length }] }
    property var queue: ({ has: false, current: "", tracks: [] })
    function readQueue() {
        const bus = Media.other ? String(Media.other.dbusName || "") : ""
        if (bus === "") { queue = ({ has: false, current: "", tracks: [] }); return }
        if (queueProc.running) { queueAgain.bus = bus; return }
        queueProc.command = ["python3", Quickshell.shellPath("modules/cart/queue.py"), bus]
        queueProc.running = true
    }
    function goTo(trackId) {
        const bus = Media.other ? String(Media.other.dbusName || "") : ""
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
        if (!musicScan.running) musicScan.running = true
        readQueue()
    }

    // ---- the controller: only while CART is open
    Process {
        id: padProc
        running: root.active
        command: ["python3", Quickshell.shellPath("modules/cart/pad.py")]
        stdout: SplitParser { onRead: line => root.padLine(String(line).trim()) }
        onRunningChanged: if (!running) { root.pad = ""; root.padHeld = false }
    }
    property bool padHeld: false         // something on the pad is held down (pad.py: hold 1 / hold 0)
    property string padWake: ""          // may the pad's port wake the machine: enabled, disabled, unknown
    property int resumes: 0              // pad.py saw the machine wake and opened the pads again
    function padLine(w) {
        if (w === "nopad") padMissing = true
        else if (w === "unpad") { pad = ""; padHeld = false }
        else if (w.indexOf("pad ") === 0) pad = w.slice(4)
        else if (w === "hold 1" || w === "hold 0") padHeld = w === "hold 1"
        else if (w.indexOf("wake ") === 0) padWake = w.slice(5)
        else if (w === "resumed") resumes++
        else if (w !== "") fromPad(w)
    }
    // ---- one source of moves (Open work 7.7). Steam Input's desktop layout turns the pad into keys as well, so one
    // press would arrive twice: as the pad's word and as a key. While a pad is there the pad wins: a key that comes
    // while something on the pad is held, or within 150 ms after its last word, is its echo and is dropped; any other
    // key waits 70 ms, in case the pad's word is only late, and then counts. With no pad every key counts at once.
    property real padAt: 0
    property int echoes: 0               // keys dropped as the pad's echo (for the tests)
    readonly property int echoMs: 150
    function fromPad(w) {
        padAt = Date.now()
        if (keyWait.word !== "") { keyWait.word = ""; keyWait.stop(); echoes++ }
        send(w)
    }
    function key(w) {
        if (!active) return
        if (pad === "") { send(w); return }
        if (padHeld || Date.now() - padAt < echoMs) { echoes++; return }
        keyWait.word = String(w)
        keyWait.restart()
    }
    Timer { id: keyWait; property string word: ""; interval: 70; onTriggered: { const w = word; word = ""; if (w !== "") root.send(w) } }

    // ---- the search under Y (Open work 7.7): games (the Steam library steam.py read), applications (their desktop
    // entries, as the apps pivot lists them) and files (files.py search). The window shows the hits as tiles and the
    // keyboard on screen; `typing` says which of the two has the focus.
    property bool searching: false
    property bool typing: false
    property string query: ""
    property string oskKey: ""           // the key the keyboard on screen has under the focus (for the tests)
    property int oskRow: 1               // where the keyboard's focus is (kept here, so a reload of the shell keeps it)
    property int oskCol: 0
    property bool oskShift: false
    property string searchFrom: ""       // the tile focused before, to come back to
    property var fileHits: []
    function startSearch() {
        if (searching) return
        searchFrom = focusKey
        query = ""; fileHits = []; typing = true; oskRow = 1; oskCol = 0; oskShift = false; searching = true
    }
    function endSearch() {
        if (!searching) return
        searching = false; typing = false
        focusKey = searchFrom
    }
    function setQuery(q) {
        query = String(q)
        if (query.trim() === "") { fileHits = []; fileWait.stop(); return }
        fileWait.restart()
    }
    function words(q) { return String(q).toLowerCase().split(/\s+/).filter(w => w !== "") }
    function hit(ws, text) { const t = String(text || "").toLowerCase(); return ws.every(w => t.indexOf(w) >= 0) }
    readonly property var gameHits: {
        const ws = words(query)
        if (!ws.length) return []
        return games.filter(g => hit(ws, g.name))
            .sort((a, b) => (a.name.toLowerCase().indexOf(ws[0]) === 0 ? 0 : 1) - (b.name.toLowerCase().indexOf(ws[0]) === 0 ? 0 : 1))
            .slice(0, 12)
            .map(g => ({ kind: "game", key: "s:game:" + g.appid, name: g.name, sub: "Steam", art: g.tall || g.wide, appid: g.appid }))
    }
    readonly property var appHits: {
        const ws = words(query)
        if (!ws.length) return []
        return (DesktopEntries.applications.values || [])
            .filter(e => e && e.id && !e.noDisplay && hit(ws, [e.name, e.genericName, (e.keywords || []).join(" ")].join(" ")))
            .map(e => ({ kind: "app", key: "s:app:" + String(e.id), id: String(e.id), name: String(e.name || e.id),
                         sub: String(e.genericName || "application"), icon: String(e.icon || ""),
                         first: String(e.name || "").toLowerCase().indexOf(ws[0]) === 0 ? 0 : 1 }))
            .sort((a, b) => (a.first - b.first) || a.name.localeCompare(b.name))
            .slice(0, 12)
    }
    readonly property var results: gameHits.concat(appHits).concat(fileHits.map(f => ({ kind: f.kind, key: "s:file:" + f.path, path: f.path,
        name: f.name, sub: f.kind === "file" ? f.path.replace(/\/[^\/]*$/, "") : f.kind, art: f.thumb || "", when: f.when })))
    Timer { id: fileWait; interval: 250; onTriggered: root.findFiles() }
    function findFiles() {
        if (fileProc.running) { fileAgain.restart(); return }
        fileProc.asked = query
        fileProc.command = ["python3", Quickshell.shellPath("modules/cart/files.py"), "search"].concat(words(query))
        fileProc.running = true
    }
    Timer { id: fileAgain; interval: 120; onTriggered: root.findFiles() }
    Process {
        id: fileProc
        property string asked: ""
        stdout: StdioCollector {
            onStreamFinished: {
                if (fileProc.asked !== root.query) return            // the words changed meanwhile: another look follows
                root.fileHits = root.parseList(text)
                const missing = root.fileHits.filter(f => f.kind === "video" && !f.thumb).map(f => f.path)
                if (missing.length && !thumbProc.running) {
                    thumbProc.command = ["python3", Quickshell.shellPath("modules/cart/thumbs.py")].concat(missing)
                    thumbProc.running = true
                }
            }
        }
    }
    function openHit(h) {
        if (!h) return
        if (h.kind === "game") { play(games.find(g => g.appid === h.appid)); return }
        if (h.kind === "app") {
            const e = DesktopEntries.byId(h.id)
            if (e) { e.execute(); Usage.bump("app:" + h.name); close() }
            return
        }
        if (h.kind === "picture" || h.kind === "video") {
            viewState = ""
            viewing = ({ kind: h.kind, index: 0, list: [{ path: h.path, name: h.name.replace(/\.[^.]*$/, ""), when: h.when, thumb: h.art }] })
            return
        }
        if (h.kind === "music") {
            const i = music.findIndex(t => t.path === h.path)
            if (i >= 0) { endSearch(); setPivot("music"); playLocal(i); return }
        }
        openFile(h.path)
    }

    // ---- the menu at the side (Open work 7.7): "quick" (volume, brightness, performance profile, sleep, leave),
    // "game" (that game's gamescope choice) or "sleep" (the question before the machine sleeps). The window draws it.
    property string side: ""
    property string sideGame: ""
    property int sideRow: 0
    function openSide(kind, appid) {
        sideGame = String(appid || ""); sideRow = 0; side = kind
        if (kind === "quick") readProfile()
    }
    function closeSide() { side = "" }
    // a session that starts in CART (config.cartAtStart, another part of 7.7; read with care: absent means no)
    readonly property bool sessionCart: Config["cartAtStart"] === true || Quickshell.env("REVISH_CART_AT_START") === "1"
    function suspend() {
        side = ""
        lastAction = "suspend"
        if (!dryRun) Quickshell.execDetached(["systemctl", "suspend"])
    }
    // the performance profile, through power-profiles-daemon when it is there ("" = it is not)
    property string profile: ""
    readonly property var profiles: ["power-saver", "balanced", "performance"]
    function readProfile() { if (!profileProc.running) profileProc.running = true }
    function setProfile(p) {
        if (profile === "" || profiles.indexOf(p) < 0) return
        profile = p
        if (!dryRun) Quickshell.execDetached(["powerprofilesctl", "set", p])
    }
    Process {
        id: profileProc
        command: ["sh", "-c", "command -v powerprofilesctl >/dev/null 2>&1 && powerprofilesctl get 2>/dev/null"]
        stdout: StdioCollector { onStreamFinished: root.profile = root.profiles.indexOf(text.trim()) >= 0 ? text.trim() : "" }
    }

    // ---- 7.7: CART as the default interface. config.cartAtStart opens it once when the session starts (leaving it
    // reaches the desktop). A reload of the shell, soft or hard (a preset applied), does not open it again: the mark in
    // $XDG_RUNTIME_DIR names this shell process (made only where CART starts, or is switched on during the session).
    // config.cartPadGuide: while CART is closed, the pad's guide button opens it (modules/cart/pad.py --guide).
    property bool startChecked: false
    FileView {
        id: startMark
        path: (Quickshell.env("XDG_RUNTIME_DIR") || "/tmp") + "/revish-cart-started-" + Quickshell.processId
        blockLoading: true
        printErrors: false
    }
    function atStart() {
        if (!Settings.loaded || startChecked) return
        startChecked = true
        if (!Config.cartAtStart || String(startMark.text()).trim() === "started") return
        startMark.setText("started\n")
        open()
    }
    Component.onCompleted: { atStart(); keepWatch() }
    Connections { target: Settings; function onLoadedChanged() { root.atStart() } }
    Connections {
        target: Config
        function onCartAtStartChanged() { if (root.startChecked && Config.cartAtStart) startMark.setText("started\n") }
    }
    Process {
        id: guideProc
        running: !root.active && Settings.loaded && Config.cartPadGuide
        command: ["python3", Quickshell.shellPath("modules/cart/pad.py"), "--guide"]
        stdout: SplitParser { onRead: line => { if (String(line).trim() === "guide") root.open() } }
    }

    // ---- a reload of the shell keeps CART as it was (Quickshell reloads the whole config when a file of it changes,
    // and on ShellLock.reload(false)): the state below is copied into a PersistentProperties on every change and
    // given back after a soft reload, so CART stays open on the same pivot, tile, search, keyboard key and side menu,
    // and the pad is read again (pad.py starts anew with `active`). A hard reload (a preset applied) starts clean.
    // `active` comes last: the window is made once the lists it shows are back.
    readonly property var keptNames: ["pivot", "focusKey", "remembered", "games", "gamesLoaded", "pictures", "videos", "music",
        "searching", "typing", "query", "searchFrom", "fileHits", "oskRow", "oskCol", "oskShift", "side", "sideGame", "sideRow",
        "viewing", "lastLaunch", "lastAction", "echoes", "active"]
    PersistentProperties {
        id: kept
        reloadableId: "revishCart"
        property string state: ""          // JSON: a JS value cannot cross into the reloaded engine
        onReloaded: root.restoreKept()
    }
    function keepWatch() { for (const k of keptNames) root[k + "Changed"].connect(keepSoon.restart) }
    Timer { id: keepSoon; interval: 100; onTriggered: root.saveKept() }
    function saveKept() { const o = {}; for (const k of keptNames) o[k] = root[k]; kept.state = JSON.stringify(o) }
    property int restores: 0             // how many soft reloads CART came back from (for the tests)
    function restoreKept() {
        let o = {}
        try { o = JSON.parse(kept.state || "{}") || {} } catch (e) { return }
        if (!o.active) return
        for (const k of keptNames) if (o[k] !== undefined) root[k] = o[k]
        restores++
        refresh()
        if (searching && query.trim() !== "") fileWait.restart()
    }

    // what the tests and the IPC read (shell.qml: target "cart")
    function stateJson() {
        return JSON.stringify({ active, pivot: pivotName, pivots, focus: focusKey, games: games.length,
                                lastGame: lastGame ? lastGame.name : "", pictures: pictures.length, videos: videos.length,
                                queue: queue.tracks.length, queueHas: !!queue.has, playing: Media.otherPlaying,
                                title: Media.other ? String(Media.other.trackTitle || "") : "", pad, padMissing, guide: guideProc.running,
                                viewing: viewItem ? viewing.kind + ":" + viewItem.path : "", viewState,
                                music: music.length, localTrack: localTrack ? localTrack.name : "", localPlaying, localMode,
                                localPos: Math.round(localPlayer.position), mpris: mprisName, mprisMissing, keepsMusic,
                                videoThumbs: videos.filter(v => !!v.thumb).length, thumbsMade,
                                searching, typing, query, oskKey, results: results.map(r => r.key), padHeld, echoes, padWake, resumes,
                                side, sideRow, sideGame, sessionCart, lastLaunch, lastAction, hint, profile, restores, silent })
    }
}
