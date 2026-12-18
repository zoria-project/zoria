"""Run the bridge's delta writer in Qt without accessing the real desktop."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(shutil.which("qs"), "requires Quickshell")
class Bridge(unittest.TestCase):
    def test_nox_toggle_covers_window_and_plumber(self):
        src = (ROOT / "services/ZoriaFs.qml").read_text()
        routes = src[src.index("    function runWinCmd"):src.rindex("}")]
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "shell.qml").write_text("""import QtQuick
import Quickshell
ShellRoot {
    property var winMap: ({"7": {title:"selected"}})
    property bool disabled: true
    property int hits: 0
    property var mock: ({
        refused: key => key === "zoriafs" && disabled,
        ask: t => hits++,
        aboutProgramOf: w => { if (w.title === "selected") hits++ },
        aboutWindow: () => hits++,
        attachPath: () => hits++
    })
""" + routes.replace("Nox.", "mock.") + """
    function probe() {
        runWinCmd("7", "nox")
        runNoxCmd("ask", "hello")
        for (const verb of ["attach", "ask", "window"]) runPlumb({action:"nox:" + verb, target:"test"})
    }
    Component.onCompleted: {
        probe()
        console.log("blocked count", hits)
        disabled = false
        probe()
        console.log("total count", hits)
        Qt.callLater(Qt.quit)
    }
}
""")
            result = subprocess.run(["qs", "--no-color", "-p", tmp], timeout=10,
                env=dict(HOME=tmp, PATH=os.environ["PATH"], XDG_RUNTIME_DIR=tmp,
                         QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software"),
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            self.assertIn("blocked count 0", result.stdout, result.stdout[-800:])
            self.assertIn("total count 5", result.stdout, result.stdout[-800:])

    def test_partial_updates_and_fault_isolation(self):
        src = (ROOT / "services/ZoriaFs.qml").read_text()
        writer = src[src.index("    property bool clipboardDirty:"):src.index("    function section(key)")]
        push = src[src.index("    readonly property var allSections:"):src.index("    Connections { target: Windows")]
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "shell.qml").write_text("""import QtQuick
import Quickshell
ShellRoot {
    property bool mounted: true
    property var mockClip: ({items: [], liveText: "test"})
    property var dirtySections: ({})
    property var proc: ({running: true, write: line => console.log("packet",line.trim())})
    property int calls: 0
    property int ws: 1
    property bool broken: false
    Timer { id: syncDebounce }
    function section(key) {
        calls++
        if (broken && key === "windows") throw Error("stale window")
        return key === "workspace" ? ws : key
    }
""" + writer.replace("Clipboard.", "mockClip.") + push + """
    Timer {
        interval: 10
        running: true
        onTriggered: {
            pushState(null, true)               // the whole snapshot, as on "ready"
            calls = 0
            for (let i=0; i<100; ++i) pushState({media:true})
            console.log("built",calls)
            ws = 2
            broken = true
            pushState({windows:true,workspace:true})
            console.log("failed",syncError)
            broken = false
            pushState({windows:true})           // what failed is asked again
            console.log("recovered",syncError === "")
            Qt.quit()
        }
    }
}
""")
            run = subprocess.run(["qs","--no-color","-p",tmp], timeout=10,
                env=dict(HOME=tmp, PATH=os.environ["PATH"], XDG_RUNTIME_DIR=tmp,
                         QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software"),
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            self.assertIn("built 100", run.stdout, run.stdout[-800:])
            self.assertIn("failed windows", run.stdout)
            self.assertIn("recovered true", run.stdout)
            packets = [json.loads(line.split("packet ",1)[1]) for line in run.stdout.splitlines() if "packet {" in line]
            self.assertEqual(len(packets), 2)
            # changes are counted (ROADMAP 8.4): the first is whole, and each carries its number
            self.assertEqual((packets[0]["seq"], packets[0]["full"]), (1, True))
            self.assertEqual(packets[1], {"cmd":"state", "workspace":2, "seq":2})

    def test_idle_changes_and_reconnect(self):
        source = (ROOT / "services/ZoriaFs.qml").read_text()
        writer = source[source.index("    property bool clipboardDirty:"):source.index("    function section(key)")]
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "shell.qml").write_text("""import QtQuick
import Quickshell
ShellRoot {
    property var mockClip: ({items: [{id: 1, text: "first"}], liveText: "first"})
    property bool fail: false
    property var proc: ({write: function(line) {
        if (fail) throw Error("offline")
        console.log("packet", line.trim())
    }})
""" + writer.replace("Clipboard.", "mockClip.") + """
    Timer {
        interval: 20
        running: true
        onTriggered: {
            const state = {workspace: 1, preset: "GHOST", panels: [{key: "net", open: true}]}
            sendChanges(state)
            for (let i = 0; i < 15; ++i) sendChanges(state)
            state.workspace = 2
            state.panels[0].open = false
            sendChanges(state)
            mockClip.liveText = ""
            mockClip.items = []
            clipboardDirty = true
            fail = true
            try { sendChanges(state) } catch (e) {}
            fail = false
            sendChanges(state)
            delete sentSections.workspace
            sendChanges(state)
            sentSections = {}
            clipboardDirty = true
            sendChanges(state)
            console.log("cachedClip", "clip" in sentSections)
            Qt.quit()
        }
    }
}
""")
            result = subprocess.run(["qs", "--no-color", "-p", tmp], timeout=10,
                env=dict(HOME=tmp, PATH=os.environ["PATH"], XDG_RUNTIME_DIR=tmp,
                         QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software"),
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            self.assertIn("cachedClip false", result.stdout, result.stdout[-1200:])
            packets = [json.loads(line.split("packet ", 1)[1])
                       for line in result.stdout.splitlines() if "packet {" in line]
            # each change is counted (ROADMAP 8.4); the count goes on past a write that failed
            self.assertEqual([p.pop("seq") for p in packets], [1, 2, 4, 5, 6])
            self.assertEqual(len(packets), 5)
            self.assertEqual(packets[0]["clip"]["now"], "first")
            self.assertEqual(packets[1], dict(cmd="state", workspace=2, panels=[dict(key="net", open=False)]))
            self.assertEqual(packets[2], dict(cmd="state", clip=dict(now="", history="")))
            self.assertEqual(packets[3], dict(cmd="state", workspace=2))
            self.assertEqual(set(packets[4]), {"cmd", "preset", "workspace", "panels", "clip"})


    def test_window_numbers_outlive_a_reload_by_the_compositors_names(self):
        """ROADMAP 8.7: a window keeps its number over a reload of the shell by Hyprland's address or Wayfire's view id;
        app and title only for a window the compositor does not name."""
        src = (ROOT / "services/ZoriaFs.qml").read_text()
        code = src[src.index("    function windowKey("):src.index("    // the launcher's panel list")]
        code = code.replace("Windows.", "mock.").replace("KWin.current", "1")
        with tempfile.TemporaryDirectory() as tmp:
            (Path(tmp) / "shell.qml").write_text("""import QtQuick
import Quickshell
ShellRoot {
    property var winIds: new Map()
    property var winKnown: []
    property int winNext: 1
    property bool sawWindows: false
    property var winMap: ({})
    function keepWindows(known) { winKnown = known }
    property var addr: new Map()
    property var mock: ({
        windows: [], titles: ({}), activeId: null, workspaceOf: null,
        isMinimized: w => false,
        hypr: null, wayfire: null
    })
    function win(app, title) { return { appId: app, title: title } }
    function numbers() { return buildWindows().map(w => w.app + ":" + w.title + "=" + w.id).join(" ") }
""" + code + """
    Component.onCompleted: {
        // Hyprland: two terminals that look the same, and a third window
        const hypr = { top: w => addr.has(w) ? { address: addr.get(w) } : null, address: t => "0x" + t.address }
        mock.hypr = hypr
        let a = win("foot", "~"), b = win("foot", "~"), c = win("mpv", "film")
        addr.set(a, "aa"); addr.set(b, "bb"); addr.set(c, "cc")
        mock.windows = [{ id: a }, { id: b }, { id: c }]
        console.log("hypr first", numbers())
        // the shell reloads: new objects, listed in another order; the addresses are Hyprland's and stay
        winIds = new Map()
        a = win("foot", "~"); b = win("foot", "~"); c = win("mpv", "film")
        addr.set(a, "aa"); addr.set(b, "bb"); addr.set(c, "cc")
        mock.windows = [{ id: c }, { id: b }, { id: a }]
        console.log("hypr again", numbers())
        // a new window that looks like a closed one is not given its number
        winIds = new Map()
        const d = win("foot", "~")
        addr.set(d, "dd")
        mock.windows = [{ id: d }]
        console.log("hypr new", numbers())

        // Wayfire: the view id where front-watch names one, app and title for the others
        mock.hypr = null
        winIds = new Map(); winKnown = []; winNext = 1
        const details = {}
        mock.wayfire = { details: details }
        const e = win("gimp", "img"), f = win("zathura", "doc")
        details["gimp\nimg"] = { pid: 0, geom: "", view: 41 }
        mock.windows = [{ id: e }, { id: f }]
        console.log("wf first", numbers(), JSON.stringify(winKnown.map(k => k.key)))
        winIds = new Map()
        const g = win("zathura", "doc"), h = win("gimp", "img")
        mock.windows = [{ id: g }, { id: h }]
        console.log("wf again", numbers())
        Qt.callLater(Qt.quit)
    }
}
""")
            result = subprocess.run(["qs", "--no-color", "-p", tmp], timeout=10,
                env=dict(HOME=tmp, PATH=os.environ["PATH"], XDG_RUNTIME_DIR=tmp,
                         QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software"),
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            out = result.stdout
            self.assertIn("hypr first foot:~=1 foot:~=2 mpv:film=3", out, out[-1500:])
            self.assertIn("hypr again mpv:film=3 foot:~=2 foot:~=1", out, out[-1500:])
            self.assertIn("hypr new foot:~=4", out, out[-1500:])
            self.assertIn('wf first gimp:img=1 zathura:doc=2 ["wf:41",""]', out, out[-1500:])
            self.assertIn("wf again zathura:doc=2 gimp:img=1", out, out[-1500:])

if __name__ == "__main__":
    unittest.main()
