"""SIPHON, the downloader, is a project of its own that ZORIA ships (scripts/build-apps.sh builds it from the project beside
this checkout, else from vendor/siphon). The copy carried here is the project's last commit and nothing else, and its look
is read by the same code as the other programs'."""
import os
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / "vendor/siphon"
PROJECT = Path(os.environ.get("SIPHON_SRC") or Path.home() / "Projects/siphon")


class Vendor(unittest.TestCase):
    def test_the_copy_is_whole(self):
        for f in ("build.sh", "src/siphon.cpp", "src/core.hpp", "src/rules.hpp", "src/window.hpp", "src/theme.hpp", "tests/test_core.py", "tests/test_window.py", "LICENSE", ".revision"):
            self.assertTrue((VENDOR / f).is_file(), f)

    def test_the_copy_is_the_projects_last_commit(self):
        if not (PROJECT / ".git").is_dir():
            self.skipTest("the SIPHON project is not on this machine: the copy is all there is")
        head = subprocess.run(["git", "-C", str(PROJECT), "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
        self.assertEqual((VENDOR / ".revision").read_text().strip(), head, "run scripts/vendor-siphon.sh")
        listed = subprocess.run(["git", "-C", str(PROJECT), "ls-tree", "-r", "--name-only", "HEAD"], capture_output=True, text=True).stdout.split("\n")
        for name in filter(None, listed):
            shown = subprocess.run(["git", "-C", str(PROJECT), "show", "HEAD:" + name], capture_output=True).stdout
            self.assertEqual((VENDOR / name).read_bytes(), shown, name)

    def test_it_reads_the_look_with_the_shells_own_code(self):
        self.assertEqual((VENDOR / "src/theme.hpp").read_text(), (ROOT / "tools/apps/apptheme.hpp").read_text())
        self.assertEqual((VENDOR / "packaging/siphon.svg").read_text(), (ROOT / "assets/app-icons/zoria-siphon.svg").read_text())
        entry = (ROOT / "integrations/applications/zoria-siphon.desktop").read_text()
        self.assertIn("Exec=sh @ROOT@/scripts/app.sh siphon %u", entry)             # ZORIA starts its own build of it
        self.assertIn("StartupWMClass=zoria-siphon", entry)
        self.assertIn('setDesktopFileName("zoria-siphon")', (VENDOR / "src/siphon.cpp").read_text())


if __name__ == "__main__":
    unittest.main()
