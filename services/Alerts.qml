// Alerts.qml — the critical warnings (the user's pick: "C", a module in the bar): what can lose work or the machine if
// nobody notices. The bar's module turns red while one lasts; each new one also pins a card (modules/alerts/AlertCards)
// that stays until it is acknowledged. An acknowledged warning stays in the bar, calmer, until its cause is gone; when
// it comes back it alerts again.
//
// Battery and temperature come from SysMon; disks, failing drives (SMART, through UDisks2), out-of-memory kills and
// failed services from `zoria-helper alerts`, once a minute. The thresholds are the ALERTS page's (Config.alert*),
// outside the presets.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    property var probe: ({})          // the last answer of zoria-helper alerts
    property int oomBase: -1          // the kernel's kill count when the shell started: only new kills alert
    property var acknowledged: ({})   // key -> when it was acknowledged (ms)
    // an acknowledged warning leaves the bar after this long, its cause there or not; it alerts again if the cause goes
    // and comes back (the tests shorten it: ZORIA_ALERT_QUIET_MS)
    readonly property int quietAfter: Number(Quickshell.env("ZORIA_ALERT_QUIET_MS")) > 0 ? Number(Quickshell.env("ZORIA_ALERT_QUIET_MS")) : 600000
    property double now: Date.now()
    property var injected: []         // warnings added over IPC (the tests, and a script that wants one)
    property bool panelOpen: false    // the cards of every warning, acknowledged ones too (a click on the module)
    // A test session (ZORIA_TEST) leaves the machine's own state out: its disks, drives, kills and services are the host's,
    // and would put a red module on every reference shot. Its warnings come over IPC instead.
    readonly property bool hostState: Quickshell.env("ZORIA_TEST") !== "1"

    function human(bytes) {
        const units = ["B", "KB", "MB", "GB", "TB"]
        let i = 0
        while (bytes >= 1000 && i < units.length - 1) { bytes /= 1000; i++ }
        return (bytes >= 10 || i === 0 ? Math.round(bytes) : bytes.toFixed(1)) + " " + units[i]
    }

    // every warning that holds now, the most urgent first: {key, short, title, text, action}
    readonly property var active: {
        if (!Config.alertsEnabled) return []
        const out = []
        if (hostState && Config.alertBattery > 0 && SysMon.batPct >= 0 && SysMon.batStatus === "Discharging" && SysMon.batPct <= Config.alertBattery)
            out.push({ key: "battery", short: "BAT " + SysMon.batPct + "%", title: "Battery at " + SysMon.batPct + "%",
                       text: "Plug in the charger: the computer switches off when it runs out.", action: "" })
        if (hostState && SysMon.temp >= Config.alertTemp)
            out.push({ key: "temp", short: "TMP " + Math.round(SysMon.temp) + "°", title: "Processor at " + Math.round(SysMon.temp) + " °C",
                       text: "Something is working it hard, or the fans cannot keep up.", action: "admin" })
        if (Config.alertSmart)
            for (const d of (probe.smart || []))
                out.push({ key: "smart:" + d.device, short: "SMART", title: "A disk is failing: " + d.model,
                           text: "Back up what matters now. (" + d.reason + ")", action: "admin" })
        if (Config.alertDisk < 100)
            for (const d of (probe.disks || []))
                if (d.used * 100 >= Config.alertDisk)
                    out.push({ key: "disk:" + d.path, short: "DSK " + Math.round(d.used * 100) + "%",
                               title: (d.path === "/" ? "The system disk" : d.path) + " is " + Math.round(d.used * 100) + "% full",
                               text: human(d.free) + " left: writing will fail when it is gone.", action: "admin" })
        if (Config.alertOom && oomBase >= 0 && (probe.oomKills || 0) > oomBase)
            out.push({ key: "oom:" + probe.oomKills, short: "OOM", title: "Out of memory",
                       text: "The system stopped " + (probe.oomVictim ? probe.oomVictim : "a program") + " to free memory.", action: "admin" })
        if (Config.alertUnits) {
            // a scope is a program someone started, not a service; one killed for its memory is told above
            const units = ((probe.failed || {}).system || []).concat(((probe.failed || {}).user || [])).filter(u => !/\.scope$/.test(u))
            if (units.length > 0)
                out.push({ key: "units:" + units.slice().sort().join(","), short: units.length > 1 ? "FAIL ×" + units.length : "FAIL",
                           title: units.length > 1 ? units.length + " services failed" : "A service failed",
                           text: units.slice(0, 4).join(", ") + (units.length > 4 ? " …" : ""), action: "admin" })
        }
        return out.concat(injected)
    }
    readonly property var pending: active.filter(a => !acknowledged[a.key])     // the ones still waiting for an answer
    readonly property var shown: panelOpen ? active : pending                   // the cards on screen
    // what the bar's module shows: the waiting ones, and the acknowledged ones for quietAfter
    readonly property var inBar: active.filter(a => !acknowledged[a.key] || now - acknowledged[a.key] < quietAfter)

    function acknowledge(key) {
        if (acknowledged[key]) return             // the first answer keeps its time
        const a = Object.assign({}, acknowledged)
        a[key] = Date.now()
        now = a[key]
        acknowledged = a
        if (pending.length === 0 && panelOpen && active.length === 0) panelOpen = false
    }
    function acknowledgeAll() {
        const a = Object.assign({}, acknowledged)
        now = Date.now()
        for (const w of active) if (!a[w.key]) a[w.key] = now
        acknowledged = a
        panelOpen = false
    }
    function inject(key, short, title, text) {
        injected = injected.filter(w => w.key !== key).concat([{ key: key, short: short, title: title, text: text, action: "" }])
    }
    function clearInjected() { injected = [] }

    // a warning that is gone may come back later: it alerts again then
    onActiveChanged: {
        const keys = active.map(a => a.key)
        let changed = false
        const a = {}
        for (const k in acknowledged) { if (keys.indexOf(k) >= 0) a[k] = acknowledged[k]; else changed = true }
        // fewer of the services you were told about is no news: the answer holds for the ones that are left
        const left = keys.find(k => k.startsWith("units:") && !a[k])
        for (const k in acknowledged) if (left && k.startsWith("units:")) {
            const told = k.slice(6).split(",")
            if (left.slice(6).split(",").every(u => told.indexOf(u) >= 0)) { a[left] = acknowledged[k]; changed = true }
        }
        if (changed) acknowledged = a
        if (active.length === 0) panelOpen = false
    }
    onInBarChanged: if (inBar.length === 0) panelOpen = false

    Timer {                                        // the clock for quietAfter, while something acknowledged is in the bar
        interval: Math.min(15000, Math.max(250, root.quietAfter / 4))
        running: root.inBar.some(a => !!root.acknowledged[a.key])
        repeat: true
        onTriggered: root.now = Date.now()
    }

    Process {
        id: proc
        command: [Quickshell.shellPath("bin/zoria-helper"), "alerts"]
        stdout: StdioCollector {
            onStreamFinished: {
                try {
                    const p = JSON.parse(text)
                    if (root.oomBase < 0) root.oomBase = p.oomKills >= 0 ? p.oomKills : 0
                    root.probe = p
                } catch (e) {}
            }
        }
    }
    Timer {
        interval: 60000
        running: Config.alertsEnabled && root.hostState
        repeat: true
        triggeredOnStart: true
        onTriggered: if (!proc.running) proc.running = true
    }
}
