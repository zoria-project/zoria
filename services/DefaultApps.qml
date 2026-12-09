// DefaultApps.qml — the default applications, picked from what is installed (Settings → Default apps). The choices and
// the choosing are bin/revish-helper apps (tools/helper/apps.cpp): the applications that offer themselves for a kind of
// file in their desktop entry, the choice kept in mimeapps.list by xdg-mime, where every program looks. The shell's own
// keys start a terminal and a file manager by command, so those two choices are written to its settings as well.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root
    property var kinds: ({})                    // key -> { label, current, choices: [{ id, name, icon, exec }] }
    readonly property var order: ["browser", "email", "fileManager", "terminal", "textEditor", "imageViewer", "videoPlayer", "musicPlayer", "pdfViewer"]
    property string status: ""
    property bool loaded: false

    function refresh() { if (!lister.running) lister.running = true }
    function choice(key) {
        const k = kinds[key]
        if (!k) return null
        if (key === "terminal" && k.current === "") {             // nothing chosen the desktop's way yet: the one the shell's keys start
            const mine = String(Config.terminal).split(/\s+/)[0].split("/").pop()
            const c = k.choices.find(x => String(x.exec).split(/\s+/)[0].split("/").pop() === mine)
            if (c) return c
        }
        return k.choices.find(c => c.id === k.current) || (k.current !== "" ? { id: k.current, name: k.current.replace(/\.desktop$/, ""), icon: "", exec: "" } : null)
    }
    function choose(key, id) {
        if (setter.running) return
        status = ""
        setter.command = [Quickshell.shellPath("bin/revish-helper"), "apps", "set", key, id]
        setter.running = true
    }
    // the command the shell's own keys run: the entry's, without the launcher script for the shell's own programs
    function commandOf(key, id, exec) {
        if (id === "revish-files.desktop") return "revish-files"
        return key === "fileManager" ? String(exec).split(/\s+/)[0].split("/").pop() : String(exec)
    }

    Process {
        id: lister
        command: [Quickshell.shellPath("bin/revish-helper"), "apps", "choices"]
        stdout: StdioCollector {
            onStreamFinished: { try { root.kinds = JSON.parse(text); root.loaded = true } catch (e) { root.status = "the applications could not be listed" } }
        }
    }
    Process {
        id: setter
        stdout: StdioCollector {
            onStreamFinished: {
                try {
                    const done = JSON.parse(text)
                    if (done.key === "terminal" || done.key === "fileManager") {
                        const item = Settings.schema.find(i => i.target === "config" && i.key === done.key)
                        if (item) Settings.set(item, root.commandOf(done.key, done.id, done.exec))
                    }
                } catch (e) {}
                root.refresh()
            }
        }
        stderr: StdioCollector { onStreamFinished: if (text.trim() !== "") root.status = text.trim().replace(/^revish-helper apps: /, "") }
    }
}
