"""SHELLAC, the music player, is a project of its own that ReviSH ships (scripts/build-apps.sh builds it from the project
beside this checkout, else from vendor/shellac). The copy carried here is the project's last commit and nothing else;
its look is read by the same code as the other programs'; ReviSH's build of it passes the project's own tests."""
import os
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / "vendor/shellac"
PROJECT = Path(os.environ.get("SHELLAC_SRC") or Path.home() / "Projects/shellac")


class Vendor(unittest.TestCase):
    def test_the_copy_is_whole(self):
        for f in ("build.sh", "src/shellac.cpp", "src/core.hpp", "src/play.hpp", "src/ui.hpp", "src/theme.hpp", "packaging/shellac.desktop",
                  "packaging/shellac.svg", "tests/test_shellac.py", "LICENSE", ".revision"):
            self.assertTrue((VENDOR / f).is_file(), f)

    def test_the_copy_is_the_projects_last_commit(self):
        if not (PROJECT / ".git").is_dir():
            self.skipTest("the SHELLAC project is not on this machine: the copy is all there is")
        head = subprocess.run(["git", "-C", str(PROJECT), "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
        self.assertEqual((VENDOR / ".revision").read_text().strip(), head, "run scripts/vendor-shellac.sh")
        listed = subprocess.run(["git", "-C", str(PROJECT), "ls-tree", "-r", "--name-only", "HEAD"], capture_output=True, text=True).stdout.split("\n")
        for name in filter(None, listed):
            shown = subprocess.run(["git", "-C", str(PROJECT), "show", "HEAD:" + name], capture_output=True).stdout
            self.assertEqual((VENDOR / name).read_bytes(), shown, name)

    def test_it_reads_the_look_with_the_shells_own_code(self):
        self.assertEqual((VENDOR / "src/theme.hpp").read_text(), (ROOT / "tools/apps/apptheme.hpp").read_text())
        self.assertEqual((VENDOR / "packaging/shellac.svg").read_bytes(), (ROOT / "assets/app-icons/shellac.svg").read_bytes())
        entry = (ROOT / "integrations/applications/shellac.desktop").read_text()
        self.assertIn("Exec=sh @ROOT@/scripts/app.sh music %F", entry)             # ReviSH starts its own build of it
        self.assertIn("StartupWMClass=shellac", entry)

    def test_what_revish_builds_passes_the_projects_own_tests(self):
        built = subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "music"], capture_output=True, text=True)
        if built.returncode != 0 or not (ROOT / "bin/revish-music").exists():
            self.skipTest("SHELLAC cannot be built here: " + built.stderr[-200:])
        env = {**os.environ, "SHELLAC_BIN": str(ROOT / "bin/revish-music")}
        r = subprocess.run([sys.executable, "-m", "unittest", "discover", "-s", str(VENDOR / "tests")], env=env, capture_output=True, text=True, timeout=900)
        self.assertEqual(r.returncode, 0, r.stderr[-1500:])


if __name__ == "__main__":
    unittest.main()
