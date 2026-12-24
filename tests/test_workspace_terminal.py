"""Use the real QMLTermWidget PTY in a private offscreen shell."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class DesktopTerminal(unittest.TestCase):
    def test_layer_and_input(self):
        surface = (ROOT / "modules/desktop/WorkspaceTerminal.qml").read_text()
        self.assertIn("WlrLayershell.layer: WlrLayer.Bottom", surface)
        self.assertIn("mask: passive ? emptyInput : null", surface)
        self.assertNotIn("FloatingWindow", surface)
        for name in ("modules/bar/TaskStrip.qml", "modules/dock/Dock.qml"):
            self.assertNotIn("WorkspaceTerms", (ROOT / name).read_text())

    @unittest.skipUnless(shutil.which("qs") and Path("/usr/lib/qt6/qml/QMLTermWidget").exists(),
                         "needs Quickshell and Qt 6 QMLTermWidget")
    def test_lifetime(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name in ("services", "config", "components", "modules/desktop"):
                shutil.copytree(ROOT / name, root / name)
            (root / "modules/bar").mkdir()                                # DeskWidgets reads the order of the blocks with it
            shutil.copy(ROOT / "modules/bar/barLayout.js", root / "modules/bar/barLayout.js")
            for name in ("presets", "assets"):
                (root / name).symlink_to(ROOT / name)
            (root / "services/KWin.qml").write_text(
                "pragma Singleton\nimport QtQuick\nQtObject { property int current: 1 }")
            surface = root / "modules/desktop/WorkspaceTerminal.qml"
            lines = surface.read_text().replace("PanelWindow {", "FloatingWindow {").splitlines()
            surface.write_text("\n".join(line for line in lines if not line.startswith(
                ("    anchors {", "    exclusionMode:", "    WlrLayershell.", "    mask:", "    Region {"))).replace(
                "    margins {", "    property QtObject margins: QtObject { property int left; property int top;").replace(
                "    Loader {", "    readonly property var terminal: loader.item\n    Loader {"))
            shutil.copytree(ROOT / "scripts/terminal-bin", root / "scripts/terminal-bin")
            (root / "bin").mkdir()
            lava = root / "bin/zoria-helper"
            lava.write_text('#!/bin/sh\ntest "$1" = lavalamp || exit 1\necho "$$ $*" > "$HOME/lava"\nexec /bin/cat\n')
            lava.chmod(0o755)
            ipc = root / "qs"
            ipc.write_text("""#!/bin/sh
case "$7" in
    theme.accent) echo '"#09bfed"' ;;
    theme.amber) echo '"#ff33cc88"' ;;
    *) exit 1 ;;
esac
""")
            ipc.chmod(0o755)
            (root / "shell.qml").write_text(r"""
//@ pragma UseQApplication
import QtQuick
import QtTest
import Quickshell
import qs.services
import qs.modules.desktop
ShellRoot {
    TestEvent { id: events }
    function drag(t, x, y, dx, dy, mods) {
        events.mousePress(t, x, y, Qt.LeftButton, mods, 5)
        events.mouseMove(t, x+dx, y+dy, 10, Qt.LeftButton, mods)
        events.mouseRelease(t, x+dx, y+dy, Qt.LeftButton, mods, 5)
    }
    Variants {
        id: terminals
        model: WorkspaceTerms.workspaces
        WorkspaceTerminal {}
    }
    Timer {
        interval: 450; running: true; repeat: true
        property int tick: 0
        onTriggered: {
            const one = terminals.instances.find(t => t.modelData === 1)
            const two = terminals.instances.find(t => t.modelData === 2)
            switch (++tick) {
            case 1:
                WorkspaceTerms.menu(1, 50, 100, null)
                break
            case 2:
                one.terminal.session.sendText("echo $$ > before\n")
                drag(one.terminal, 90, 90, 15, 5, Qt.ControlModifier | Qt.ShiftModifier)
                if (one.entry.x === 65 && one.entry.y === 105) console.log("moved")
                drag(one.terminal, 647, 377, -53, -46, Qt.NoModifier)
                if (one.entry.w === 597 && one.entry.h === 334) console.log("resized")
                drag(one.terminal, 10, 10, 49, 0, Qt.NoModifier)
                one.terminal.copyClipboard()
                if (Quickshell.clipboardText) console.log("selection copied")
                KWin.current = 2
                WorkspaceTerms.menu(2, 70, 80, null)
                WorkspaceTerms.menu(2, 70, 80, null)
                Menus.items[1].run()
                break
            case 3:
                if (!one.visible && two.visible && two.terminal.clearBackground && one.entry.w === 597)
                    console.log("separate workspaces")
                two.terminal.session.sendText("lavalamp\n")
                WorkspaceTerms.menu(2, 70, 80, null)
                Menus.items[2].run()
                KWin.current = 1
                break
            case 4:
                if (one.visible && !two.visible && two.passive)
                    one.terminal.session.sendText("echo $$ > after; exit\n")
                break
            case 5:
                KWin.current = 2
                if (!one && two) console.log("shell removed")
                WorkspaceTerms.update(2, {passive:false})
                break
            case 6:
                if (two && !two.passive) console.log("input enabled")
                WorkspaceTerms.paneMenu(2, 0, 0, null)
                Menus.items.find(i => i?.label === "Fill Wallpaper").run()
                WorkspaceTerms.split(2, "x")
                WorkspaceTerms.split(-1, "y")
                break
            case 7: {
                const right = terminals.instances.find(t => t.modelData === -1)
                const below = terminals.instances.find(t => t.modelData === -2)
                if (right.tile.h + below.tile.h === two.tile.h && right.tile.w + two.tile.w === two.sw)
                    console.log("tiled")
                const old = two.tile.w
                WorkspaceTerms.resize(2, two.tile.right, 20)
                if (two.tile.w === old + 20) console.log("divider")
                right.terminal.session.sendText("echo $$ > sibling\n")
                break
            }
            case 8:
                WorkspaceTerms.close(2)
                WorkspaceTerms.close(-2)
                break
            case 9: {
                const remaining = terminals.instances[0]
                if (remaining.tile.w === remaining.sw && WorkspaceTerms.has(2)) console.log("reflow")
                remaining.terminal.session.sendText("echo $$ > survivor; exit\n")
                break
            }
            case 10:
                if (!terminals.instances.length) console.log("closed")
                Qt.quit()
            }
        }
    }
}
""")
            env = dict(PATH=tmp + ":" + os.environ["PATH"], HOME=tmp, SHELL="/bin/sh", XDG_RUNTIME_DIR=tmp,
                       QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software", ZORIA_TEST="1",
                       QT_FORCE_STDERR_LOGGING="1", DBUS_SESSION_BUS_ADDRESS="disabled:")
            result = subprocess.run([shutil.which("qs"), "--no-color", "-p", tmp], env=env, cwd=tmp,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=20)
            log = result.stdout
            for check in ("tiled", "divider", "reflow", "selection copied", "resized", "moved", "separate workspaces", "shell removed", "input enabled", "closed"):
                self.assertIn(check, log, log[-2000:])
            self.assertEqual((root / "sibling").read_text(), (root / "survivor").read_text())
            self.assertEqual((root / "before").read_text(), (root / "after").read_text())
            self.assertIn("lavalamp 09bfed 33cc88", (root / "lava").read_text())
            self.assertNotRegex(log, r"Workspace(Pty|Terminal|Terms)\.qml:\d+:.*(Error|Binding loop)")


if __name__ == "__main__":
    unittest.main()
