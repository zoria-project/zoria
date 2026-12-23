"""SYSADMIN, the admin panel, is a project of its own that ZORIA ships (scripts/build-apps.sh builds it from the project beside
this checkout, else from vendor/sysadmin). The copy carried here is the project's last commit and nothing else, its look is
read by the same code as the other programs', and every way into the admin panel goes through services/Sysadmin.qml."""
import json
import os
import re
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / "vendor/sysadmin"
PROJECT = Path(os.environ.get("SYSADMIN_SRC") or Path.home() / "Projects/sysadmin")


class Vendor(unittest.TestCase):
    def test_the_copy_is_whole(self):
        for f in ("build.sh", "src/sysadmin.cpp", "src/window.hpp", "src/cats.hpp", "src/diag.hpp", "src/desktop.hpp", "src/theme.hpp", "tests/test_sysadmin.sh", "tests/drive.cpp", "tests/windows.py", "LICENSE", ".revision"):
            self.assertTrue((VENDOR / f).is_file(), f)

    def test_the_copy_is_the_projects_last_commit(self):
        if not (PROJECT / ".git").is_dir():
            self.skipTest("the SYSADMIN project is not on this machine: the copy is all there is")
        head = subprocess.run(["git", "-C", str(PROJECT), "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
        self.assertEqual((VENDOR / ".revision").read_text().strip(), head, "run scripts/vendor-sysadmin.sh")
        listed = subprocess.run(["git", "-C", str(PROJECT), "ls-tree", "-r", "--name-only", "HEAD"], capture_output=True, text=True).stdout.split("\n")
        for name in filter(None, listed):
            shown = subprocess.run(["git", "-C", str(PROJECT), "show", "HEAD:" + name], capture_output=True).stdout
            self.assertEqual((VENDOR / name).read_bytes(), shown, name)

    def test_it_is_dressed_and_started_as_zorias(self):
        self.assertEqual((VENDOR / "src/theme.hpp").read_text(), (ROOT / "tools/apps/apptheme.hpp").read_text())
        self.assertEqual((VENDOR / "packaging/sysadmin.svg").read_text(), (ROOT / "assets/app-icons/zoria-sysadmin.svg").read_text())
        entry = (ROOT / "integrations/applications/zoria-sysadmin.desktop").read_text()
        self.assertIn("Exec=sh @ROOT@/scripts/app.sh sysadmin\n", entry)           # ZORIA starts its own build of it
        self.assertIn("StartupWMClass=zoria-sysadmin", entry)
        self.assertIn('id = "zoria-sysadmin"', (VENDOR / "src/sysadmin.cpp").read_text())


class WaysIn(unittest.TestCase):
    def test_everything_that_opened_the_panel_asks_the_one_service(self):
        for f in [ROOT / "shell.qml", *(ROOT / "modules").rglob("*.qml"), *(ROOT / "services").glob("*.qml")]:
            if f.parent.name == "admin" or f.name == "Sysadmin.qml":
                continue
            self.assertNotRegex(f.read_text(), r"Ui\.admin\s*=[^=]", f"{f.name} opens the panel past services/Sysadmin.qml")
        self.assertIn("function toggleAdmin() { Sysadmin.toggle() }", (ROOT / "services/Ui.qml").read_text())

    def test_the_views_asked_for_are_views_of_the_program(self):
        """A view named in the shell that the program does not know would open nothing."""
        cats = (VENDOR / "src/cats.hpp").read_text()
        renamed = dict(re.findall(r'(\w+): "(\w+)"', re.search(r"renamed: \(\{(.*?)\}\)", (ROOT / "services/Sysadmin.qml").read_text()).group(1)))
        asked = set()
        for f in (ROOT / "modules").rglob("*.qml"):
            asked |= set(re.findall(r'Sysadmin\.open\("(\w+)"\)', f.read_text()))
        self.assertGreaterEqual(asked, {"snapshots", "diag", "map", "trace", "packages", "aimodels", "containers", "units"})
        for view in {renamed.get(v, v) for v in asked} | set(renamed.values()):
            self.assertIn(f'"{view}"', cats, view)

    def test_the_keys(self):
        keys = {e[0]: e[1] for e in json.loads((ROOT / "assets/keys.json").read_text())["keys"]}
        self.assertEqual((keys["Meta+comma"], keys["Meta+Escape"]), (["qs", "ui:admin"], ["qs", "ui:session"]))


if __name__ == "__main__":
    unittest.main()
