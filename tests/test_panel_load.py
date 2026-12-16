"""Compile the real floating panels in Quickshell without opening windows or starting services."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(shutil.which("qs"), "requires Quickshell")
class PanelLoad(unittest.TestCase):
    def test_components(self):
        names = sorted(p.stem for p in (ROOT / "modules/panels").glob("*.qml")
                       if "\nFloatingPanel {" in p.read_text())
        self.assertIn("DownloadsPanel", names)
        with tempfile.TemporaryDirectory() as tmp:
            config = Path(tmp) / "probe"
            config.mkdir()
            for directory in ("config", "services", "components", "modules", "assets"):
                (config / directory).symlink_to(ROOT / directory)
            (config / "shell.qml").write_text("""//@ pragma UseQApplication
import QtQuick
import Quickshell
import qs.modules.panels
ShellRoot {
""" + "".join("    Component { " + name + " {} }\n" for name in names) + """
    Component.onCompleted: { console.log("PANELS_COMPILED"); Qt.callLater(Qt.quit) }
}
""")
            result = subprocess.run(["qs", "--no-color", "-p", config], timeout=12,
                env=dict(HOME=tmp, PATH=os.environ["PATH"], XDG_RUNTIME_DIR=tmp,
                         XDG_CONFIG_HOME=tmp, QT_QPA_PLATFORMTHEME="basic", QT_QPA_PLATFORM="offscreen",
                         QT_QUICK_BACKEND="software", DBUS_SESSION_BUS_ADDRESS="unix:path="+tmp+"/bus"),
                stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            self.assertIn("PANELS_COMPILED", result.stdout, result.stdout[-1600:])
            self.assertEqual(result.returncode, 0, result.stdout[-1600:])


if __name__ == "__main__":
    unittest.main()
