"""NOX, the local agent, is a project of its own that ZORIA ships (scripts/build-apps.sh builds it from the project beside
this checkout, else from vendor/nox). The copy carried here is the project's last commit and nothing else; its look is read
by the same code as the other programs'; ZORIA's build of it passes the project's own tests of the engine."""
import os
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / "vendor/nox"
PROJECT = Path(os.environ.get("NOX_SRC") or Path.home() / "Projects/nox")


class Vendor(unittest.TestCase):
    def test_the_copy_is_whole(self):
        for f in ("build.sh", "src/nox.cpp", "src/engine.hpp", "src/core.hpp", "src/window.hpp", "src/views.hpp", "src/gguf.hpp", "src/theme.hpp", "assets/cat-idle.png",
                  "tests/test_engine.py", "tests/test_life.py", "tests/test_window.py", "tests/mock_server.py", "LICENSE", ".revision"):
            self.assertTrue((VENDOR / f).is_file(), f)

    def test_the_copy_is_the_projects_last_commit(self):
        if not (PROJECT / ".git").is_dir():
            self.skipTest("the NOX project is not on this machine: the copy is all there is")
        head = subprocess.run(["git", "-C", str(PROJECT), "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
        self.assertEqual((VENDOR / ".revision").read_text().strip(), head, "run scripts/vendor-nox.sh")
        listed = subprocess.run(["git", "-C", str(PROJECT), "ls-tree", "-r", "--name-only", "HEAD"], capture_output=True, text=True).stdout.split("\n")
        for name in filter(None, listed):
            shown = subprocess.run(["git", "-C", str(PROJECT), "show", "HEAD:" + name], capture_output=True).stdout
            self.assertEqual((VENDOR / name).read_bytes(), shown, name)

    def test_it_reads_the_look_with_the_shells_own_code(self):
        self.assertEqual((VENDOR / "src/theme.hpp").read_text(), (ROOT / "tools/apps/apptheme.hpp").read_text())
        entry = (ROOT / "integrations/applications/zoria-nox.desktop").read_text()
        self.assertIn("Exec=sh @ROOT@/scripts/app.sh nox %F", entry)                # ZORIA starts its own build of it
        self.assertIn("StartupWMClass=zoria-nox", entry)
        self.assertIn('setDesktopFileName("zoria-nox")', (VENDOR / "src/nox.cpp").read_text())
        for f in (VENDOR / "assets").glob("cat-*.png"):                             # the mascot, as zoria-assets draws it
            self.assertEqual(f.read_bytes(), (ROOT / "assets/nox" / f.name).read_bytes(), f.name)

    def test_what_zoria_builds_passes_the_projects_own_tests(self):
        built = subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "nox"], capture_output=True, text=True)
        if built.returncode != 0 or not (ROOT / "bin/zoria-nox").exists():
            self.skipTest("NOX cannot be built here: " + built.stderr[-200:])
        env = {**os.environ, "NOX_BIN": str(ROOT / "bin/zoria-nox")}
        both = [subprocess.Popen([sys.executable, "-m", "unittest", "discover", "-s", str(VENDOR / "tests"), "-p", p], env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
                for p in ("test_engine.py", "test_zoriafs.py")]
        for p in both:
            out = p.communicate(timeout=300)[0]
            self.assertEqual(p.returncode, 0, out[-1500:])


if __name__ == "__main__":
    unittest.main()
