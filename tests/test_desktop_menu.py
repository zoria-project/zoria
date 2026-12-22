"""Offscreen TUNER, including the CIRRUS layout, with an isolated state directory."""
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(shutil.which("qs"), "needs Quickshell")
class DesktopMenu(unittest.TestCase):
    def test_composition(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name in ("config", "services", "components", "modules"):
                shutil.copytree(ROOT / name, root / name)
            for name in ("presets", "scripts", "assets"):
                (root / name).symlink_to(ROOT / name)
            (root / "shell.qml").write_text("""
import QtQuick
import Quickshell
import qs.services
import qs.config
import qs.modules.panels
ShellRoot {
    SettingsPanel { id: panel; group: "WORKSPACES" }
    readonly property var terms: WorkspaceTerms
    function findEditor(item) {
        if (item.objectName === "desktopMenuEditor") return item
        for (const child of item.children) {
            const found = findEditor(child)
            if (found) return found
        }
        return null
    }
    function labels() { return Menus.desktop(Qt.RightButton).map(i => i ? i.label : "-").join("|") }
    Timer {
        interval: 500; running: true; repeat: true
        property int tick: 0
        onTriggered: {
            ++tick
            const e = findEditor(panel.contentItem)
            if (tick === 1 && e) {
                e.expanded = true
                e.commit(["separator","pin","pin","unknown","launcher"])
                if (labels() !== "Desktop Terminal…|Applications…") return
                e.toggle("workspaceTerminal")
                if (labels() !== "Applications…") return
                e.toggle("workspaceTerminal")
                e.move("workspaceTerminal", -1)
                e.toggle("panel:net")
                e.move("panel:net",-1)
                if (labels() !== "Desktop Terminal…|FATHOM|Applications…") return
                e.commit([])
                if (labels() !== "") return
                e.toggle("workspaceTerminal")
                console.log("editor works")
                Config.surfaceStyle = "glass"
                Config.barStyle = "taskbar"
                panel.group = "BEHAVIOUR"                       // the Control Panel's own page of it
            }
            if (tick === 2 && panel.aero && e) {
                e.expanded = true
                e.toggle("files")
                if (labels() === "Desktop Terminal…|Home Folder") console.log("aero works")
            }
            if (tick === 3) Config.surfaceStyle = "flat"
            if (tick === 4) { if (!panel.aero && panel.group === "WORKSPACES" && findEditor(panel.contentItem)) console.log("back works"); Qt.quit() }
        }
    }
}
""")
            env = dict(PATH=os.environ["PATH"], HOME=tmp, XDG_RUNTIME_DIR=tmp,
                       QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software",
                       QT_FORCE_STDERR_LOGGING="1", DBUS_SESSION_BUS_ADDRESS="disabled:",
                       ZORIA_TEST="1", ZORIA_COMPOSITOR="wayfire", ZORIA_NO_FS="1")
            result = subprocess.run(["qs", "--no-color", "-p", tmp], env=env, cwd=tmp,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=40)
            issues = [line for line in result.stdout.splitlines() if any(
                word in line for word in ("TypeError", "ReferenceError", "Binding loop", "caused by", "DesktopMenuEditor", "works"))]
            self.assertIn("editor works", result.stdout, issues[:8])
            self.assertIn("aero works", result.stdout, issues[:8])
            self.assertIn("back works", result.stdout, issues[:8])               # out of the Control Panel: the page that has it now
            self.assertFalse([line for line in issues if "works" not in line][:4])
            saved = next(root.rglob("settings.json"))
            self.assertEqual(json.loads(saved.read_text())["config.desktopMenuItems"], ["workspaceTerminal", "files"])


if __name__ == "__main__":
    unittest.main()
