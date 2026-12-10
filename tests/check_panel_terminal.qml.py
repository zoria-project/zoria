"""Isolated QML load/geometry/palette test; does not load user state or start shells."""
from pathlib import Path
import tempfile, shutil, subprocess, os
repo = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix="revish-qml-check-") as tmp:
    root = Path(tmp)
    for folder in ("config", "components"):
        shutil.copytree(repo / folder, root / folder)
    for folder in ("services", "panels", "assets", "runtime"):
        (root / folder).mkdir()
    (root / "runtime").chmod(0o700)
    shutil.copy(repo / "services/TerminalTheme.qml", root / "services")
    shutil.copy(repo / "assets/terminal-palettes.json", root / "assets")
    shutil.copy(repo / "modules/panels/FloatingPanel.qml", root / "panels")
    stubs = {
        "Compositor": 'property bool labwc: false',
        "Settings": 'property bool loaded: true',
        "Themes": 'property string current: ""; function pushSoon() {}',
        "Debug": 'function off(part) { return false }',
        "Ui": 'property var targetScreen: null; property bool authPending: false',
        "Panels": 'signal activated(string key); signal minimizeRequested(string key); function setMinimized(k,v) {}; property bool loaded: true; property var geom: ({cfg:{x:0,y:-200,w:4000,h:4000,positioned:true}}); function label(k) { return k }; function isOpen(k) { return false }; function setOpen(k,v) {}; function setGeometry(k,g) {}'
    }
    for name, body in stubs.items():
        (root / "services" / (name + ".qml")).write_text('pragma Singleton\nimport QtQuick\nimport Quickshell\nSingleton { ' + body.replace('};', '}') + ' }')
    (root / "shell.qml").write_text('''import QtQuick
import Quickshell
import qs.services
import qs.config
import qs.panels
ShellRoot {
    readonly property var terminal: TerminalTheme
    FloatingPanel { id: panel; key: "cfg"; minHeight: 200 }
    Component.onCompleted: { Config.surfaceStyle = "glass"; Config.barStyle = "taskbar"; Config.fastfetchProfile = "aero"; Config.terminalPalette = "auto" }
    Timer { interval: 250; running: true; onTriggered: {
        try {
        if (String(TerminalTheme.bg) !== "#0c0c0c") throw new Error("Aero palette failed")
        if (panel.implicitHeight > panel.safeHeight || panel.implicitWidth > panel.safeWidth) throw new Error("Oversized saved geometry")
        Config.terminalPalette = "nextstep"
        if (String(TerminalTheme.bg) !== "#eeeeee") throw new Error("Explicit palette failed")
        console.log("PASS independent terminal palette and bounded panel geometry")
        } catch (e) { console.log("FAIL " + e) }
        Qt.quit()
    } }
}
''')
    env = dict(os.environ, QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software", XDG_RUNTIME_DIR=str(root/"runtime"), XDG_STATE_HOME=str(root/"state"), XDG_CACHE_HOME=str(root/"cache"))
    result = subprocess.run(["qs", "-p", str(root)], env=env, text=True, capture_output=True, timeout=10)
    output = result.stdout + result.stderr
    if result.returncode or "PASS independent" not in output or "TypeError" in output or "ReferenceError" in output:
        raise RuntimeError(output)
    print("PASS independent terminal palette and bounded panel geometry")
