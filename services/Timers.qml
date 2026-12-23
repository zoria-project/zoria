// Timers.qml — stopwatch with laps + any number of countdowns.
// A finished countdown sends a critical notification and plays a sound three times.
// While countdowns run the machine can be kept awake (Config.timerKeepAwake).
pragma Singleton
import QtQuick
import Quickshell
import qs.config

Singleton {
    id: root

    property real now: Date.now()

    // ---------------------------------------------------------------- stopwatch
    property bool swRunning: false
    property real swStarted: 0        // ms timestamp of the current run
    property real swAccum: 0          // ms from earlier runs
    property var laps: []             // [{ n, total, split }]
    readonly property real swElapsed: swAccum + (swRunning ? now - swStarted : 0)

    // HOURGLASS as an application (ROADMAP Open work 7.4): the countdowns run here in the shell, where the bar's chip and
    // the alarm are; the application shows them (services/HostedMirror.qml) and sends what is clicked
    HostedMirror {
        id: mirror
        key: "timer"
        state: ({ swRunning: root.swRunning, swStarted: root.swStarted, swAccum: root.swAccum, laps: root.laps, timers: root.timers })
        onReceived: s => {
            root.swRunning = !!s.swRunning; root.swStarted = s.swStarted || 0; root.swAccum = s.swAccum || 0
            root.laps = s.laps || []; root.timers = s.timers || []; root.now = Date.now()
        }
    }
    function byId(id) { return timers.find(x => x.id === id) || null }
    // what the application may ask for (Panels.fromApp): a countdown goes by its id
    function fromApp(fn, a) {
        switch (fn) {
        case "swToggle": swToggle(); break
        case "swLap": swLap(); break
        case "swReset": swReset(); break
        case "addText": addText(a[0], a[1]); break
        case "pause": if (byId(a[0])) pause(byId(a[0])); break
        case "restart": if (byId(a[0])) restart(byId(a[0])); break
        case "plus": if (byId(a[0])) plus(byId(a[0]), Number(a[1]) || 0); break
        case "remove": if (byId(a[0])) remove(byId(a[0])); break
        case "clearDone": clearDone(); break
        default: return false
        }
        return true
    }

    function swToggle() {
        if (mirror.forward("swToggle")) return
        if (swRunning) { swAccum += Date.now() - swStarted; swRunning = false }
        else { swStarted = Date.now(); swRunning = true }
    }
    function swLap() {
        if (mirror.forward("swLap")) return
        if (swElapsed <= 0) return
        const prev = laps.length ? laps[0].total : 0
        laps = [{ n: laps.length + 1, total: swElapsed, split: swElapsed - prev }].concat(laps)
    }
    function swReset() { if (mirror.forward("swReset")) return; swRunning = false; swAccum = 0; swStarted = 0; laps = [] }

    // ---------------------------------------------------------------- countdowns
    // { id, label, duration, endsAt, left, paused, done, silent, reminderId }
    property var timers: []
    property int nextId: 1
    readonly property var active: timers.filter(t => !t.done)
    readonly property var running: timers.filter(t => !t.done && !t.paused)
    // the countdown that ends first (for the bar chip)
    readonly property var soonest: running.length ? running.slice().sort((a, b) => a.endsAt - b.endsAt)[0] : null

    function remaining(t) { return t.done ? 0 : t.paused ? t.left : Math.max(0, t.endsAt - now) }

    // "25m", "1h30m", "90s", "10" (minutes), "12:30" (mm:ss), "1:02:03"
    function parseDuration(s) {
        s = String(s || "").trim().toLowerCase()
        if (s === "") return 0
        if (/^\d+(\.\d+)?$/.test(s)) return Number(s) * 60000
        if (/^\d+(:\d{1,2}){1,2}$/.test(s)) {
            const p = s.split(":").map(Number)
            return (p.length === 3 ? p[0] * 3600 + p[1] * 60 + p[2] : p[0] * 60 + p[1]) * 1000
        }
        if (!/^(\d+(\.\d+)?\s*(h|m|s)[a-z]*\s*)+(\d+)?$/.test(s)) return 0       // "5m tea" is no time: nothing is set by half a word
        let ms = 0, matched = false
        const re = /(\d+(?:\.\d+)?)\s*(h|m|s)/g
        let m
        while ((m = re.exec(s)) !== null) {
            matched = true
            ms += Number(m[1]) * (m[2] === "h" ? 3600000 : m[2] === "m" ? 60000 : 1000)
        }
        // "1h30" = 1 h 30 min
        const tail = s.match(/h\s*(\d+)$/)
        if (matched && tail) ms += Number(tail[1]) * 60000
        return matched ? ms : 0
    }
    function fmt(ms, withTenths) {
        ms = Math.max(0, ms)
        const h = Math.floor(ms / 3600000), m = Math.floor(ms % 3600000 / 60000), s = Math.floor(ms % 60000 / 1000)
        const pad = n => String(n).padStart(2, "0")
        return (h > 0 ? h + ":" + pad(m) : pad(m)) + ":" + pad(s) + (withTenths ? "." + Math.floor(ms % 1000 / 100) : "")
    }

    function add(duration, label, options) {
        if (!(duration > 0)) return null
        const o = options || ({})
        const t = { id: nextId++, label: label || fmt(duration), duration: duration,
            endsAt: o.endsAt || Date.now() + duration, left: 0, paused: false, done: false,
            silent: !!o.silent, reminderId: o.reminderId || 0, duty: o.duty || "" }
        timers = timers.concat([t])
        return t
    }
    function addText(text, label) {
        if (mirror.inApp) return parseDuration(text) > 0 && mirror.forward("addText", [String(text), label || ""]) ? ({}) : null
        return add(parseDuration(text), label)
    }
    function update(t) { timers = timers.map(x => x.id === t.id ? t : x) }
    function pause(t) {
        if (mirror.forward("pause", [t.id])) return
        const c = Object.assign({}, t)
        if (c.paused) { c.endsAt = Date.now() + c.left; c.paused = false }
        else { c.left = Math.max(0, c.endsAt - Date.now()); c.paused = true }
        update(c)
    }
    function restart(t) { if (mirror.forward("restart", [t.id])) return; const c = Object.assign({}, t); c.endsAt = Date.now() + c.duration; c.paused = false; c.done = false; update(c) }
    function plus(t, ms) {
        if (mirror.forward("plus", [t.id, ms])) return
        const c = Object.assign({}, t)
        const left = Math.max(0, c.paused ? c.left : c.endsAt - Date.now()) + ms
        if (left <= 0) return                                   // no less than nothing
        if (c.paused) c.left = left; else c.endsAt = Date.now() + left
        c.duration = Math.max(left, c.duration + ms)
        c.done = false                                          // more time: it runs again
        update(c)
    }
    function remove(t) { if (mirror.forward("remove", [t.id])) return; timers = timers.filter(x => x.id !== t.id) }
    function removeReminder(id) { timers = timers.filter(x => x.reminderId !== id) }
    function moveReminder(id, at) {
        timers = timers.map(x => x.reminderId === id
            ? Object.assign({}, x, { endsAt: at, duration: Math.max(1, at - Date.now()), paused: false, done: false }) : x)
    }
    function linkReminder(r) {
        if (!r || timers.some(x => x.reminderId === r.id)) return
        const duration = Math.max(1, r.at - Date.now())
        add(duration, "REMIND · " + r.text, { endsAt: r.at, silent: true, reminderId: r.id })
    }
    function clearDone() { if (mirror.forward("clearDone")) return; timers = timers.filter(x => !x.done) }

    function finish(t) {
        const c = Object.assign({}, t)
        c.done = true
        update(c)
        if (c.duty) Duties.addSpent(c.duty, c.duration)            // a countdown started from a STRATA task: its time noted there
        if (!c.silent) {
            Quickshell.execDetached(["notify-send", "-a", "ZORIA", "-u", "critical", "-i", "alarm-symbolic",
                "TIMER // " + c.label, "finished · " + fmt(c.duration)])
            Quickshell.execDetached(["sh", "-c",
                "f=/usr/share/sounds/freedesktop/stereo/alarm-clock-elapsed.oga; [ -f \"$f\" ] || f=/usr/share/sounds/freedesktop/stereo/complete.oga; "
                + "for i in 1 2 3; do pw-play \"$f\" 2>/dev/null || paplay \"$f\" 2>/dev/null || break; done"])
        }
    }

    Timer {
        interval: root.swRunning ? 100 : 500
        repeat: true
        running: root.swRunning || root.running.length > 0
        onTriggered: {
            root.now = Date.now()
            if (!mirror.inApp) for (const t of root.running) if (t.endsAt <= root.now) root.finish(t)      // the shell rings
        }
    }

    // keep the machine awake while a countdown runs (only releases a lock it took itself)
    property bool heldSleepLock: false
    readonly property bool wantAwake: !mirror.inApp && Config.timerKeepAwake && running.length > 0
    onWantAwakeChanged: {
        if (wantAwake && !SleepLock.active) { SleepLock.setActive(true); heldSleepLock = true }
        else if (!wantAwake && heldSleepLock) { SleepLock.setActive(false); heldSleepLock = false }
    }
}
