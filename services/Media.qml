// Media.qml — active MPRIS player (the playing one, otherwise the first).
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Services.Mpris
import qs.config

Singleton {
    id: root
    // A browser is not a media player (the user, 2026-12-09): whatever plays in a tab stays out of the bar, CONTROL,
    // TAPEDECK and the media keys' target; Spotify and the real players are what is shown. "Browsers as media
    // players" in the settings brings them back.
    readonly property var browsers: /firefox|librewolf|zen|chrom|brave|vivaldi|opera|epiphany|falkon|qutebrowser|dragnet|browser/
    function who(p) { return (String(p.desktopEntry || "") + " " + String(p.identity || "") + " " + String(p.dbusName || "")).toLowerCase() }
    function isBrowser(p) { return !!p && browsers.test(who(p)) }
    readonly property var players: (Mpris.players.values || []).filter(p => Config.mediaBrowsers || !isBrowser(p))
    // a player picked in the MEDIA panel wins while it exists; otherwise the playing one
    property string pinned: ""        // dbusName
    readonly property var active: {
        const ps = players
        if (pinned !== "") for (let i = 0; i < ps.length; i++) if (ps[i].dbusName === pinned) return ps[i]
        for (let i = 0; i < ps.length; i++) if (ps[i].isPlaying) return ps[i]
        return ps.length > 0 ? ps[0] : null
    }
    function pin(p) { pinned = p ? p.dbusName : "" }
    // CART's own music player shows itself as an MPRIS player too (zoria-cart mpris), so the bar, the popup and the
    // media keys reach it like any other. CART itself must not take that face for "another player": it would pause its
    // own music when it starts it. `other` is the active player leaving CART's face out, for CART's use.
    readonly property string cartBus: "org.mpris.MediaPlayer2.zoria_cart"
    function isCart(p) { return !!p && String(p.dbusName || "").indexOf(cartBus) === 0 }
    readonly property var others: players.filter(p => !isCart(p))
    readonly property var other: {
        const ps = others
        if (pinned !== "") for (let i = 0; i < ps.length; i++) if (ps[i].dbusName === pinned) return ps[i]
        for (let i = 0; i < ps.length; i++) if (ps[i].isPlaying) return ps[i]
        return ps.length > 0 ? ps[0] : null
    }
    readonly property bool otherPlaying: other !== null && other.isPlaying
    readonly property bool hasPlayer: active !== null
    // something to show: a player with a track, or one that plays (a player sitting idle is not worth a card)
    readonly property bool hasTrack: hasPlayer && (String(active.trackTitle || "") !== "" || active.isPlaying)
    readonly property bool playing: hasPlayer && active.isPlaying
    readonly property string title: hasPlayer ? (active.trackTitle || "") : ""
    readonly property string artist: hasPlayer ? (active.trackArtist || "") : ""
    readonly property string track: title      // the song's name, for STRATA (which keeps no window titles: tests/test_strata.py)
    readonly property string label: artist !== "" ? artist + " — " + title : title

    // ------------------------------------------------------------------ music, for STRATA's "what played"
    // Every player that plays music counts, whichever it is and whether or not it is the one the panel shows; a
    // browser or a video player is not music, whatever it plays (a film's name is not a song).
    readonly property var notMusic: /firefox|librewolf|zen|chrom|brave|vivaldi|opera|epiphany|falkon|qutebrowser|dragnet|browser|mpv|vlc|celluloid|haruna|totem|smplayer|kodi|showtime|clapper|dragon|kaffeine|parole/
    function isMusic(p) {
        if (!p) return false
        return !notMusic.test(who(p))
    }
    // the players making music now, each as { who, artist, track, label }
    readonly property var musicNow: {
        const out = []
        for (const p of players) {
            if (!p.isPlaying || !isMusic(p)) continue
            const track = String(p.trackTitle || ""), by = String(p.trackArtist || "")
            if (track === "") continue
            out.push({ who: String(p.dbusName || ""), artist: by, track: track, label: by !== "" ? by + " — " + track : track })
        }
        return out
    }

    // control helpers: every jump is followed by a position resync (resetting any stale seek guard and snapping to 0 on track restart)
    function resetClock() { guardUntil = 0; drift = 0; baseline = 0; baseWall = Date.now(); pos = 0; peakPos = 0; playGeneration++ }
    function toggle(p) { const t = p || active; if (t) { t.togglePlaying(); resyncSoon() } }
    // A player takes back "can go next" for a moment while it changes the track. The buttons must not dim under the
    // pointer then, nor a second click be lost: for that moment the last answer stands.
    property bool changing: false
    // TAPEDECK's COLOR / MONO switch: the cover in its own colours, or with the colour taken out
    property bool colorArt: true
    property Timer changed: Timer { interval: 900; onTriggered: root.changing = false }
    function canNext(p) { const t = p || active; return !!t && (t.canGoNext || changing) }
    function canPrevious(p) { const t = p || active; return !!t && (t.canGoPrevious || changing) }
    function next(p) { const t = p || active; if (canNext(t)) { changing = true; changed.restart(); resetClock(); t.next(); resyncSoon() } }
    function previous(p) { const t = p || active; if (canPrevious(t)) { changing = true; changed.restart(); resetClock(); t.previous(); resyncSoon() } }
    function seekBy(sec, p) {
        const t = p || active
        if (!t || !t.canSeek) return
        t.seek(sec)
        hold(Math.max(0, pos + sec))
    }

    // Cover art arrives with every MPRIS property burst. Feeding an Image straight from that
    // binding crashed quickshell inside QQuickImageBase::loadPixmap, so the URL settles here first.
    property string art: ""
    // The picture a player names, or, for one that says which file plays and names no picture, the one found for
    // that file (scripts/cover-art.sh: inside the file, else cover.jpg and the like beside it).
    function plain(s) { try { return decodeURIComponent(s) } catch (e) { return s } }          // a bare % in a name is a name still
    readonly property string localFile: {
        if (!hasPlayer) return ""
        const meta = active.metadata || ({})
        const url = String(meta["xesam:url"] || "")
        return url.indexOf("file://") === 0 ? plain(url.slice(7)) : url.indexOf("/") === 0 ? url : ""
    }
    property string foundArt: ""               // for foundFor only
    property string foundFor: ""
    readonly property string rawArt: !hasPlayer ? "" : String(active.trackArtUrl || "") !== "" ? String(active.trackArtUrl)
        : (foundFor === localFile && foundArt !== "" ? "file://" + foundArt : "")
    onRawArtChanged: artDelay.restart()
    onLocalFileChanged: lookForArt()
    function lookForArt() {
        if (!hasPlayer || localFile === "" || String(active.trackArtUrl || "") !== "" || foundFor === localFile) return
        if (finder.running) { finder.again = true; return }
        finder.file = localFile
        finder.command = ["sh", Quickshell.shellPath("scripts/cover-art.sh"), localFile]
        finder.running = true
    }
    Process {
        id: finder
        property string file: ""
        property bool again: false
        stdout: StdioCollector { onStreamFinished: { root.foundArt = text.trim(); root.foundFor = finder.file } }
        onExited: if (again) { again = false; root.lookForArt() }
    }
    Timer {
        id: artDelay
        interval: 120
        onTriggered: root.art = root.rawArt
    }

    function fmtTime(s) {
        if (!(s > 0)) return "0:00"
        const m = Math.floor(s / 60), r = Math.floor(s % 60)
        return m + ":" + (r < 10 ? "0" : "") + r
    }

    // ------------------------------------------------------------------ position
    // MPRIS never notifies about the position on its own, and reading the player only gives
    // a fresh value right after positionChanged(). So the shell runs its own clock: it starts
    // from what the player reports, ticks with wall time while playing, and is pulled back to
    // the player every couple of seconds (and on every jump).
    property real pos: 0                       // seconds — this is what the UI shows
    property int playGeneration: 0             // increments whenever a track starts afresh or replays from the beginning
    property real peakPos: 0                   // furthest position reached during the current play
    readonly property real len: hasPlayer && active.length > 0 ? active.length : 0
    readonly property real frac: len > 0 ? Math.max(0, Math.min(1, pos / len)) : 0

    property real baseline: 0                  // last position read from the player
    property double baseWall: 0                // Date.now() at that read
    property double guardUntil: 0              // ignore the player right after our own seek
    property bool asking: false                // inside playerPosition(): the signal we emit ourselves
    property bool syncing: false               // inside syncPosition(): a signal raised on the way never re-enters it

    function playerPosition() {
        if (!active) return 0
        asking = true                          // our own question is not news: its echo must not start another round
        try {
            active.positionChanged()           // ask the player for a current value
        } catch (e) {}
        asking = false
        const p = Number(active.position) + drift
        return isFinite(p) && p >= 0 ? p : 0
    }

    // What the player itself says. The position read above is worked out from the last change the player announced, so a
    // song that starts over, is rewound or wraps at its end (repeat one) without a word is missed, and the clock runs on
    // past the song. Every couple of seconds the player is asked on the bus; when it is somewhere else, the clock goes
    // there, and `drift` keeps it there until the player next announces a change itself.
    property real drift: 0
    Process {
        id: truth
        property string bus: ""
        command: ["busctl", "--user", "get-property", bus, "/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player", "Position"]
        stdout: StdioCollector { onStreamFinished: root.heardPosition(truth.bus, text) }
    }
    function askPlayer() {
        if (truth.running || !active) return
        truth.bus = String(active.dbusName || "")
        if (truth.bus !== "") truth.running = true
    }
    function heardPosition(bus, text) {
        if (!active || String(active.dbusName || "") !== bus || Date.now() < guardUntil) return
        const m = /^x\s+(-?\d+)/.exec(String(text).trim())
        if (!m) return
        const real = Math.max(0, Number(m[1]) / 1e6)
        const r = active.rate > 0 ? active.rate : 1
        const mine = playing ? baseline + (Date.now() - baseWall) / 1000 * r : baseline
        if (Math.abs(real - mine) < 1.2) return                 // in step
        drift += real - mine
        if (peakPos > 5 && real < 2.5 && real + 4 < peakPos) { peakPos = 0; playGeneration++ }
        baseline = real
        baseWall = Date.now()
        pos = real
        if (pos > peakPos) peakPos = pos
    }
    Timer {
        interval: 2000
        repeat: true
        running: root.playing
        onTriggered: root.askPlayer()
    }
    function hold(v) {                          // we know where the track is: trust it for a moment
        if (peakPos > 5 && v < 2.5 && v + 4 < peakPos) { peakPos = 0; playGeneration++ }
        baseline = Math.max(0, v)
        baseWall = Date.now()
        guardUntil = baseWall + 1200
        pos = baseline
        if (pos > peakPos) peakPos = pos
    }
    function syncPosition() {
        if (!active) { baseline = 0; pos = 0; peakPos = 0; return }
        if (Date.now() < guardUntil || syncing) return
        syncing = true
        const fresh = playerPosition()
        syncing = false
        if (peakPos > 5 && fresh < 2.5 && fresh + 4 < peakPos) { peakPos = 0; playGeneration++ }
        baseline = fresh
        baseWall = Date.now()
        pos = baseline
        if (pos > peakPos) peakPos = pos
    }
    function tick() {
        if (!hasPlayer) { pos = 0; return }
        if (!playing) { pos = baseline; return }
        const r = active.rate > 0 ? active.rate : 1
        const p = baseline + (Date.now() - baseWall) / 1000 * r
        if (len > 0 && p >= len + 0.4 && Date.now() >= guardUntil) { syncPosition(); askPlayer(); return }   // catch Repeat-One wrap back to 0:00
        pos = len > 0 ? Math.min(len, p) : p
        if (pos > peakPos) peakPos = pos
    }
    function seekTo(f, p) {
        const t = p || active
        if (!t || !t.canSeek || !(len > 0)) return
        const target = Math.max(0, Math.min(len, f * len))
        if (t.positionSupported) t.position = target
        else t.seek(target - playerPosition())
        hold(target)
    }

    Timer {                                     // smooth movement
        interval: 200
        repeat: true
        running: root.playing
        onTriggered: root.tick()
    }
    Timer {                                     // the truth, now and then
        interval: 2000
        repeat: true
        running: root.hasPlayer
        onTriggered: root.syncPosition()
    }
    // a jump can take a moment to reach the player (and MPRIS reports it late): ask a few times
    Timer {
        id: resync
        interval: 150
        repeat: true
        property int left: 0
        onTriggered: { root.syncPosition(); if (--left <= 0) stop() }
    }
    function resyncSoon() {
        resync.left = 8            // ~1.2 s of catching up
        resync.restart()
        syncPosition()
    }

    Connections {
        target: root.active
        ignoreUnknownSignals: true
        function onIsPlayingChanged() { root.resyncSoon() }
        function onPlaybackStateChanged() { root.resyncSoon() }
        function onTrackTitleChanged() { root.resetClock(); root.resyncSoon() }
        function onUniqueIdChanged() { root.resetClock(); root.resyncSoon() }
        function onTrackAlbumChanged() { root.resyncSoon() }
        function onLengthChanged() { root.resyncSoon() }
        function onMetadataChanged() { root.resyncSoon() }
        function onRateChanged() { root.resyncSoon() }
        function onPostSeeked() { root.guardUntil = 0; root.drift = 0; root.resyncSoon() }
        function onPositionChanged() {
            if (root.asking || root.syncing || Date.now() < root.guardUntil || !root.active) return
            const p = Number(root.active.position)
            if (isFinite(p) && p >= 0) {
                root.drift = 0                                  // the player's own news: nothing to correct any more
                if (root.peakPos > 5 && p < 2.5 && p + 4 < root.peakPos) { root.peakPos = 0; root.playGeneration++ }
                root.baseline = p; root.baseWall = Date.now(); root.pos = p
                if (p > root.peakPos) root.peakPos = p
            }
        }
    }
    onActiveChanged: { resetClock(); resyncSoon() }
}
