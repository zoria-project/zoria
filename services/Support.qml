// Support.qml — a word about support, twice a year (ROADMAP 202; README "Support"). ZORIA is free; once every six
// months one notification says where to buy its maker a coffee, with OPEN and "Not again". Never in the first month
// of use (the first start is written down, $XDG_STATE_HOME/zoria/support.json), never more than once in half a year,
// and Settings → Desktop → Notifications turns it off (config.supportNote).
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    readonly property string url: "https://buymeacoffee.com/voyd0molnar"
    readonly property real day: 86400000
    readonly property real firstAfter: 30 * day
    readonly property real every: 182 * day
    property real first: 0                     // the first start this account had (epoch ms)
    property real last: 0                      // the last time the word was said
    property bool loaded: false
    readonly property bool due: loaded && Config.supportNote && first > 0
                                && Date.now() - first >= firstAfter && Date.now() - last >= every

    function save() { file.setText(JSON.stringify({ first: first, last: last }) + "\n") }
    function report() { return JSON.stringify({ first: first, last: last, due: due, on: Config.supportNote, loaded: loaded }) }
    function say() {                           // the notification itself
        last = Date.now()
        save()
        if (!asker.running) asker.running = true
    }
    function check() { if (due) say() }

    Process {
        id: asker
        command: ["notify-send", "-a", "ZORIA", "-i", Quickshell.shellPath("assets/brand/zoria-project.svg"),
                  "-A", "open=Open the page", "-A", "off=Not again",
                  "A word about support",
                  "ZORIA is free and stays free. If it has earned a place on your desktop, you can buy its maker a coffee. "
                  + "This note comes twice a year at most."]
        stdout: SplitParser {
            onRead: line => {
                const a = String(line).trim()
                if (a === "open") Quickshell.execDetached(["xdg-open", root.url])
                else if (a === "off") Settings.set(Settings.schema.find(i => i.target === "config" && i.key === "supportNote"), false)
            }
        }
    }
    Timer {                                    // a while after the start, then every six hours
        running: root.loaded
        interval: 6 * 3600 * 1000
        triggeredOnStart: false
        repeat: true
        onTriggered: root.check()
    }
    Timer { running: root.loaded; interval: 120000; onTriggered: root.check() }
    FileView {
        id: file
        path: Quickshell.statePath("support.json")
        printErrors: false
        onLoaded: {
            try {
                const d = JSON.parse(file.text()) || {}
                root.first = Number(d.first) || 0
                root.last = Number(d.last) || 0
            } catch (e) {}
            if (root.first <= 0) { root.first = Date.now(); root.save() }
            root.loaded = true
        }
        onLoadFailed: { root.first = Date.now(); root.save(); root.loaded = true }
    }
}
