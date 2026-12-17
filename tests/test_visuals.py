"""Render real task buttons in isolation and check the bundled Fastfetch output."""
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class Visuals(unittest.TestCase):
    @unittest.skipUnless(shutil.which("fastfetch"), "needs fastfetch")
    def test_fetch(self):
        for width in (48, 80):
            env = dict(os.environ, XDG_CONFIG_HOME=str(ROOT / "integrations"), COLUMNS=str(width))
            command = ["fastfetch", "--pipe", "true", "--show-errors", "true"]
            if width < 72:
                command += ["--logo", "none"]
            out = subprocess.check_output(command, env=env, text=True, timeout=8)
            self.assertIn("Z O R I A", out)
            self.assertIn("MACHINE", out)
            self.assertNotIn("Unknown", out)
            for line in out.splitlines():
                parts = re.split(r"\x1b\[(\d+)G", line)
                if len(parts) == 3:
                    self.assertLessEqual(int(parts[1])-1+len(parts[2]), width, line)

    @unittest.skipUnless(shutil.which("qs"), "needs Quickshell")
    def test_tasks(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name in ("config", "services", "components", "modules"):
                shutil.copytree(ROOT / name, root / name)
            for name in ("assets", "presets", "scripts"):
                (root / name).symlink_to(ROOT / name)
            windows = root / "services/Windows.qml"
            windows.write_text("""pragma Singleton
import QtQuick
QtObject {
    property var dockWindows: [{id:1, cls:"first-app"}, {id:2, cls:"another-long-name"}]
    property var windows: dockWindows
    property int activeId: 1
}""")
            (root / "shell.qml").write_text("""
import QtQuick
import Quickshell
import qs.modules.bar
import qs.components
import qs.services
import qs.config
ShellRoot {
    FloatingWindow {
        visible: true; implicitWidth: 400; implicitHeight: 50
        TaskStrip { id: strip; width: 380; height: 40; adaptive: true; showPins: false }   // room for two names: narrower, adaptive drops them (TaskViewport)
    }
    function count(item, type) {
        if (!item.visible) return 0
        let n = (type === "icon" ? item instanceof AppIcon : item instanceof Txt) && item.width > 0 ? 1 : 0
        if (item instanceof AppIcon) return n
        for (const child of item.children) n += count(child, type)
        return n
    }
    Timer {
        interval: 300; repeat: true; running: true
        property int tick: 0
        onTriggered: {
            const item = Settings.schema.find(i => i.key === "panelTaskLabels")
            if (tick > 0) console.log("tasks", Config.panelTaskLabels, count(strip.contentItem,"icon"), count(strip.contentItem,"name"))
            if (tick === 3) { Qt.quit(); return }
            Config.panelTaskLabels = Settings.coerce(item, [false,true,"names"][tick++])
        }
    }
}
""")
            env = dict(HOME=tmp, XDG_RUNTIME_DIR=tmp, PATH=os.environ["PATH"], LANG="C.UTF-8",
                       QT_QPA_PLATFORM="offscreen", QT_QUICK_BACKEND="software", REVISH_TEST="1",
                       DBUS_SESSION_BUS_ADDRESS="disabled:", QT_FORCE_STDERR_LOGGING="1")
            result = subprocess.run(["qs", "--no-color", "-p", tmp], env=env, cwd=tmp,
                                    stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=15)
            for expected in ("tasks icons 2 0", "tasks icons + names 2 2", "tasks names 0 2"):
                self.assertIn(expected, result.stdout, result.stdout[-1200:])
            self.assertNotRegex(result.stdout, r"TaskStrip.qml.*(Error|Binding loop)")


if __name__ == "__main__":
    unittest.main()
