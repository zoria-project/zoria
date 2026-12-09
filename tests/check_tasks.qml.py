"""Load the real TASKS list offscreen with isolated service fixtures."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

repo = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix="rev-tasks-") as tmp:
    root = Path(tmp)
    for folder in ("config", "services", "components", "modules/panels", "runtime"):
        (root / folder).mkdir(parents=True)
    (root / "runtime").chmod(0o700)
    shutil.copy(repo / "modules/panels/WindowList.qml", root / "modules/panels")
    shutil.copy(repo / "components/taskSearch.js", root / "components")
    (root / "components/Txt.qml").write_text("import QtQuick\nText {}")
    (root / "components/AppIcon.qml").write_text("import QtQuick\nItem { property string source; property string fallbackText; property color ink }")
    (root / "config/Theme.qml").write_text('''pragma Singleton
import QtQuick
import Quickshell
Singleton { property int radius: 0
property color accent: "white"
property color bgRaised: "gray"
property color onAccent: Qt.rgba(0, 0, 0, 1)
property color fg: "white"
property color fgDim: "gray"
property int fontSmall: 12
property int fontLarge: 16 }
''')
    (root / "modules/panels/FloatingPanel.qml").write_text('''import QtQuick
Item { property string key
property bool modern
property int defaultWidth; width: defaultWidth; height: 180 }
''')
    stubs = {
        "Compositor": "property bool labwc: true; property bool nativeSession: true",
        "Icons": 'function resolve(a, b) { return "" }',
        "Panels": 'function setOpen(key, value) {}',
        "Windows": '''property var activeId: null
property var workspaceOf: new Map()
property var titles: ({})
property var tasksFrom: null
function whereYouAre() { return null }
property bool wantPlaces: false
function workspaceLabel(w) { return w && w.ws ? String(w.ws) : "" }
function isMinimized(w) { return false }
property var windows: []
property int activations: 0
function byRecency(list) { return list }
function activate(id) { activations++ }''',
    }
    for name, body in stubs.items():
        (root / "services" / (name + ".qml")).write_text("pragma Singleton\nimport QtQuick\nimport Quickshell\nSingleton { " + body + " }")
    (root / "shell.qml").write_text('''import QtQuick
import Quickshell
import qs.services
import qs.modules.panels
ShellRoot {
    WindowList { id: panel; width: 440; height: 300 }
    Timer { interval: 100; running: true; onTriggered: {
        const wins = []
        for (let i = 0; i < 12; i++) wins.push({id: {title: i === 1 ? "Firefox" : i > 9 ? "Notes" : "Files " + i, ws: i % 3 + 1}, cls: i === 4 ? "org.example.Editor" : "app"})
        Windows.windows = wins
        panel.openPanel()
        panel.typeChar("f"); panel.typeChar("i"); panel.typeChar("r")
        if (panel.selectedIndex !== 1) { console.log("FAIL search"); Qt.quit(); return }
        // two windows with one title are told apart; an application is found by its name too
        if (panel.names[10] !== "Notes" || panel.names[11] !== "Notes  (2)") { console.log("FAIL same title " + panel.names[11]); Qt.quit(); return }
        panel.cancelInput(); panel.typeChar("e"); panel.typeChar("d"); panel.typeChar("i")
        if (panel.selectedIndex !== 4) { console.log("FAIL search by application " + panel.selectedIndex + " " + panel.typeBuffer + " " + JSON.stringify(panel.sortedWindows.map(w => panel.windowName(w)))); Qt.quit(); return }
        // the selection stays on its window while others open and close above and below it
        const chosen = wins[4].id
        Windows.windows = [{id: {title: "New one", ws: 1}, cls: "app"}].concat(wins)
        if (panel.sortedWindows[panel.selectedIndex].id !== chosen) { console.log("FAIL selection moved when a window opened"); Qt.quit(); return }
        Windows.windows = wins.filter((w, i) => i !== 0 && i !== 2)
        if (panel.sortedWindows[panel.selectedIndex].id !== chosen) { console.log("FAIL selection moved when windows closed"); Qt.quit(); return }
        Windows.windows = wins.filter((w, i) => i !== 4)
        if (panel.selectedIndex < 0 || panel.selectedIndex >= panel.sortedWindows.length) { console.log("FAIL selection lost"); Qt.quit(); return }
        Windows.windows = wins
        panel.cancelInput(); panel.selectedIndex = 0; panel.keep()
        panel.pushDigit(1)
        panel.shown = false
        check.restart()
    } }
    Timer { id: check; interval: 650; onTriggered: {
        if (Windows.activations !== 0) console.log("FAIL delayed activation after close")
        else {
            panel.shown = true
            panel.pushDigit(1)
            panel.moveSelection(1)
            finalCheck.restart()
        }
    } }
    Timer { id: finalCheck; interval: 650; onTriggered: {
        console.log(Windows.activations === 0 ? "PASS tasks search and cancelled input" : "FAIL delayed activation after navigation")
        Qt.quit()
    } }
}
''')
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
               XDG_RUNTIME_DIR=str(root / "runtime"), XDG_STATE_HOME=str(root / "state"),
               XDG_CACHE_HOME=str(root / "cache"), XDG_CONFIG_HOME=str(root / "config-home"))
    result = subprocess.run(["qs", "-p", str(root)], env=env, capture_output=True, text=True, timeout=10)
    output = result.stdout + result.stderr
    if result.returncode or "PASS tasks" not in output or any(error in output for error in ("FAIL", "ReferenceError", "TypeError")):
        raise RuntimeError(output)
    print("PASS tasks search and cancelled input")
