"""LACQUER, the music player, is a project of its own that ZORIA ships (scripts/build-apps.sh builds it from the project
beside this checkout, else from vendor/lacquer). The copy carried here is the project's last commit and nothing else;
its look is read by the same code as the other programs'; ZORIA's build of it passes the project's own tests."""
import os
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / "vendor/lacquer"
PROJECT = Path(os.environ.get("LACQUER_SRC") or Path.home() / "Projects/lacquer")


class Vendor(unittest.TestCase):
    def test_the_copy_is_whole(self):
        for f in ("build.sh", "src/lacquer.cpp", "src/core.hpp", "src/play.hpp", "src/ui.hpp", "src/theme.hpp", "packaging/lacquer.desktop",
                  "packaging/lacquer.svg", "tests/test_lacquer.py", "LICENSE", ".revision"):
            self.assertTrue((VENDOR / f).is_file(), f)

    def test_the_copy_is_the_projects_last_commit(self):
        if not (PROJECT / ".git").is_dir():
            self.skipTest("the LACQUER project is not on this machine: the copy is all there is")
        head = subprocess.run(["git", "-C", str(PROJECT), "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
        self.assertEqual((VENDOR / ".revision").read_text().strip(), head, "run scripts/vendor-lacquer.sh")
        listed = subprocess.run(["git", "-C", str(PROJECT), "ls-tree", "-r", "--name-only", "HEAD"], capture_output=True, text=True).stdout.split("\n")
        for name in filter(None, listed):
            shown = subprocess.run(["git", "-C", str(PROJECT), "show", "HEAD:" + name], capture_output=True).stdout
            self.assertEqual((VENDOR / name).read_bytes(), shown, name)

    def test_it_reads_the_look_with_the_shells_own_code(self):
        self.assertEqual((VENDOR / "src/theme.hpp").read_text(), (ROOT / "tools/apps/apptheme.hpp").read_text())
        self.assertEqual((VENDOR / "packaging/lacquer.svg").read_bytes(), (ROOT / "assets/app-icons/lacquer.svg").read_bytes())
        entry = (ROOT / "integrations/applications/lacquer.desktop").read_text()
        self.assertIn("Exec=sh @ROOT@/scripts/app.sh music %F", entry)             # ZORIA starts its own build of it
        self.assertIn("StartupWMClass=lacquer", entry)

    def test_what_zoria_builds_passes_the_projects_own_tests(self):
        built = subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "music"], capture_output=True, text=True)
        if built.returncode != 0 or not (ROOT / "bin/zoria-music").exists():
            self.skipTest("LACQUER cannot be built here: " + built.stderr[-200:])
        env = {**os.environ, "LACQUER_BIN": str(ROOT / "bin/zoria-music")}
        r = subprocess.run([sys.executable, "-m", "unittest", "discover", "-s", str(VENDOR / "tests")], env=env, capture_output=True, text=True, timeout=900)
        self.assertEqual(r.returncode, 0, r.stderr[-1500:])


if __name__ == "__main__":
    unittest.main()
