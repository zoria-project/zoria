// Notes.qml — markdown scratchpad files in ~/<Config.notesDir>. Plain files: edit them
// with anything else too; the panel reloads the list when it opens.
pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io
import qs.config

Singleton {
    id: root

    // ZORIA_NOTES_DIR: the tests' private folder, so a test session never reads or writes your notes
    readonly property string dir: Quickshell.env("ZORIA_NOTES_DIR") || (Quickshell.env("HOME") + "/" + Config.notesDir)
    property var files: []            // [{ name, mtime, size }], newest first
    property string current: ""
    property string text: ""          // editor contents of the current note
    property bool dirty: false
    property bool loading: false
    property string status: ""

    function q(s) { return "'" + String(s).replace(/'/g, "'\\''") + "'" }
    function pathOf(name) { return dir + "/" + name }
    function sh(cmd, done) {
        const p = procComp.createObject(root, { callback: done || null })
        p.command = ["sh", "-c", cmd]
        p.running = true
    }

    function refresh(selectName) {
        sh("mkdir -p " + q(dir) + " && cd " + q(dir)
           + " && { ls -1 *.md >/dev/null 2>&1 || printf '# scratch\\n\\n' > scratch.md; }"
           + " && find . -maxdepth 1 -name '*.md' -printf '%T@\\t%s\\t%f\\n' | sort -rn", out => {
            root.files = out.split("\n").filter(l => l.indexOf("\t") > 0).map(l => {
                const p = l.split("\t")
                return { mtime: Number(p[0]) * 1000, size: Number(p[1]), name: p.slice(2).join("\t") }
            })
            const want = selectName || root.current
            if (want && root.files.some(f => f.name === want)) { if (want !== root.current) open(want) }
            else if (root.files.length) open(root.files[0].name)
        })
    }

    function open(name) {
        if (name === current && !loading) return
        flush()
        current = name
        dirty = false
        loading = true
        loader.path = ""
        loader.path = pathOf(name)
    }

    function edit(t) {
        if (loading || t === text) return
        text = t
        dirty = true
        saveTimer.restart()
    }
    function flush() {
        saveTimer.stop()
        if (!dirty || current === "") return
        const w = writerComp.createObject(root, { path: pathOf(current) })
        w.setText(text)
        dirty = false
        status = "saved " + Qt.formatTime(new Date(), "HH:mm:ss")
    }

    function create(title) {
        let base = String(title || "").trim().replace(/[\/\\:*?"<>|\n]+/g, "-").replace(/\.md$/i, "").replace(/^[.\s-]+/, "")
        if (base === "") base = "note-" + Qt.formatDateTime(new Date(), "yyyyMMdd-HHmm")
        flush()
        // never overwrite: name.md, name-2.md, …
        sh("cd " + q(dir) + " && n=" + q(base) + " && f=\"$n.md\" && i=2 && while [ -e \"$f\" ]; do f=\"$n-$i.md\"; i=$((i+1)); done"
           + " && printf '# %s\\n\\n' " + q(title || base) + " > \"$f\" && printf '%s' \"$f\"", out => refresh(out.trim()))
    }
    // a new note with its text, from elsewhere; the one open here stays open. done(name), or done("") when it failed
    function keep(title, body, done) {
        let base = String(title || "").replace(/[\/\\:*?"<>|\n]+/g, "-").replace(/^[.\s-]+|[.\s-]+$/g, "").slice(0, 80)
        if (base === "") base = "note-" + Qt.formatDateTime(new Date(), "yyyyMMdd-HHmm")
        sh("mkdir -p " + q(dir) + " && cd " + q(dir) + " && set -C && n=" + q(base) + " && f=\"$n.md\" && i=2"
           + " && while ! : 2>/dev/null > \"$f\"; do [ $i -gt 999 ] && exit 1; f=\"$n-$i.md\"; i=$((i+1)); done; printf '%s' \"$f\"", out => {
            const name = out.trim()
            if (name === "") { done(""); return }
            const w = writerComp.createObject(root, { path: pathOf(name) })
            w.saved.connect(() => { done(name); refresh() })
            w.saveFailed.connect(() => done(""))
            w.setText("# " + title + "\n\n" + body + "\n")
        })
    }
    function rename(newTitle) {
        if (current === "") return
        let base = String(newTitle || "").trim().replace(/[\/\\:*?"<>|\n]+/g, "-").replace(/\.md$/i, "").replace(/^[.\s-]+/, "")
        if (base === "" || base + ".md" === current) return
        const target = base + ".md"
        if (dirty) {                                            // written first, under the name it has: a late write would bring the old file back
            const w = writerComp.createObject(root, { path: pathOf(current) })
            w.saved.connect(() => move(target))
            w.saveFailed.connect(() => { dirty = true; status = "not saved: the note keeps its name" })
            saveTimer.stop()
            dirty = false
            w.setText(text)
        } else move(target)
    }
    function move(target) {
        sh("cd " + q(dir) + " && [ ! -e " + q(target) + " ] && mv -n " + q(current) + " " + q(target) + " && echo ok", out => {
            if (out.trim() === "ok") { current = target; refresh(target) } else status = "a note with that name exists"
        })
    }
    function remove() {
        if (current === "") return
        const f = pathOf(current)
        saveTimer.stop()
        dirty = false
        current = ""
        text = ""
        sh("gio trash " + q(f) + " 2>/dev/null || kioclient move " + q(f) + " trash:/ 2>/dev/null || rm -f " + q(f), () => refresh(""))
    }

    Timer { id: saveTimer; interval: 700; onTriggered: root.flush() }

    FileView {
        id: loader
        printErrors: false
        watchChanges: false
        onLoaded: { root.text = loader.text(); root.loading = false; root.dirty = false; root.status = "" }
        onLoadFailed: { root.text = ""; root.loading = false; root.status = "could not read " + root.current }
    }
    Component {
        id: writerComp
        FileView {
            id: w
            printErrors: true
            preload: false
            onSaved: Qt.callLater(() => w.destroy())
            onSaveFailed: { root.status = "save failed"; Qt.callLater(() => w.destroy()) }
        }
    }
    Component {
        id: procComp
        Process {
            id: p
            property var callback
            stdout: StdioCollector { onStreamFinished: { if (p.callback) p.callback(text) } }
            onExited: Qt.callLater(() => p.destroy())
        }
    }
}
