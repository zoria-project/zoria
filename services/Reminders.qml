// Reminders.qml — one-shot reminders with a notification, kept in
// ~/.local/state/quickshell/by-shell/<id>/reminders.json so a shell reload never loses them.
// Times: "18:30" (next time it is that o'clock), "25m", "1h30", "2h", "90s".
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io

Singleton {
    id: root

    property var items: []            // [{ id, at (ms since epoch), text, command }]
    property int nextId: 1
    property real now: Date.now()
    property bool loaded: false

    readonly property var upcoming: items.slice().sort((a, b) => a.at - b.at)
    readonly property var soonest: upcoming.length ? upcoming[0] : null
    readonly property int count: items.length

    // "18:30" -> the next 18:30; anything Timers understands -> that long from now
    function parseWhen(text) {
        const s = String(text || "").trim()
        const clock = s.match(/^(\d{1,2})[:.](\d{2})$/)
        if (clock) {
            const hour = Number(clock[1]), minute = Number(clock[2])
            if (hour < 0 || hour > 23 || minute < 0 || minute > 59) return 0
            const d = new Date()
            d.setSeconds(0, 0)
            d.setHours(hour, minute)
            if (d.getTime() <= Date.now()) d.setDate(d.getDate() + 1)
            return d.getTime()
        }
        const ms = Timers.parseDuration(s)
        return ms > 0 ? Date.now() + ms : 0
    }

    function safeCommand(command) {
        const c = String(command || "").trim()
        if (c === "") return true
        if (/[\r\n]/.test(c)) return false
        return !/(^|[;&|]\s*)(sudo|doas|pkexec|su)(\s|$)/i.test(c)
    }

    function add(whenText, text, command) {
        const at = parseWhen(whenText)
        const cmd = String(command || "").trim()
        if (!(at > 0) || !safeCommand(cmd)) return null
        const r = { id: nextId++, at: at, text: String(text || "").trim() || "reminder", command: cmd }
        items = items.concat([r])
        Timers.linkReminder(r)
        save()
        return r
    }
    // one string: "18:30 buy milk" / "25m stretch"
    function addLine(line) {
        const s = String(line || "").trim()
        const i = s.indexOf(" ")
        return i < 0 ? add(s, "") : add(s.slice(0, i), s.slice(i + 1))
    }
    function remove(r) {
        items = items.filter(x => x.id !== r.id)
        Timers.removeReminder(r.id)
        save()
    }
    function snooze(r, ms) {
        items = items.map(x => x.id === r.id ? Object.assign({}, x, { at: Date.now() + ms }) : x)
        Timers.moveReminder(r.id, Date.now() + ms)
        save()
    }
    function clearAll() {
        for (const r of items) Timers.removeReminder(r.id)
        items = []
        save()
    }

    // "in 12 min", "at 18:30", "2 h 5 min"
    function when(r) {
        const left = r.at - now
        if (left <= 0) return "now"
        const d = new Date(r.at)
        const hhmm = String(d.getHours()).padStart(2, "0") + ":" + String(d.getMinutes()).padStart(2, "0")
        if (left < 3600000) return Math.max(1, Math.round(left / 60000)) + " min · " + hhmm
        if (left < 86400000) return Math.floor(left / 3600000) + " h " + Math.round(left % 3600000 / 60000) + " min · " + hhmm
        return Math.round(left / 86400000) + " d · " + hhmm
    }

    function fire(r, missed) {
        Quickshell.execDetached(["notify-send", "-a", "ReviSH", "-u", "critical", "-i", "appointment-soon",
            "REMINDER" + (missed ? " // missed" : ""), r.text])
        Quickshell.execDetached(["sh", "-c",
            "f=/usr/share/sounds/freedesktop/stereo/message.oga; [ -f \"$f\" ] || f=/usr/share/sounds/freedesktop/stereo/complete.oga; "
            + "pw-play \"$f\" 2>/dev/null || paplay \"$f\" 2>/dev/null || true"])
        if (r.command && safeCommand(r.command)) Quickshell.execDetached(["sh", "-lc", r.command])
        Timers.removeReminder(r.id)
        items = items.filter(x => x.id !== r.id)
        save()
    }

    Timer {
        interval: 5000
        repeat: true
        running: root.items.length > 0
        triggeredOnStart: true
        onTriggered: {
            root.now = Date.now()
            for (const r of root.items.slice()) if (r.at <= root.now) root.fire(r, false)
        }
    }

    function save() {
        if (loaded) file.setText(JSON.stringify({ items: items, nextId: nextId }, null, 2) + "\n")
    }

    FileView {
        id: file
        path: Quickshell.statePath("reminders.json")
        printErrors: false
        onLoaded: {
            try {
                const o = JSON.parse(file.text())
                root.items = (o.items || []).filter(r => r && r.at > 0)
                root.nextId = o.nextId || (root.items.length + 1)
            } catch (e) {}
            root.loaded = true
            for (const r of root.items) if (r.at > Date.now()) Timers.linkReminder(r)
            // anything due while the shell was not running
            const late = root.items.filter(r => r.at <= Date.now())
            for (const r of late) root.fire(r, true)
        }
        onLoadFailed: root.loaded = true
    }
}
