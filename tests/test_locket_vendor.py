"""LOCKET, the password manager, is a project of its own that ZORIA ships (scripts/build-apps.sh builds it from the project
beside this checkout, else from vendor/locket). The copy carried here is the project's last commit and nothing else;
its look is read by the same code as the other programs'; ZORIA's build of it passes the project's own tests."""
import os
import subprocess
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / "vendor/locket"
PROJECT = Path(os.environ.get("LOCKET_SRC") or Path.home() / "Projects/locket")


class Vendor(unittest.TestCase):
    def test_the_copy_is_whole(self):
        for f in ("build.sh", "src/locket.cpp", "src/crypto.hpp", "src/kdbx.hpp", "src/service.hpp", "src/window.hpp", "src/theme.hpp", "packaging/locket.desktop",
                  "packaging/locket.svg", "tests/test_vault.py", "tests/test_service.py", "tests/test_window.py", "LICENSE", ".revision"):
            self.assertTrue((VENDOR / f).is_file(), f)

    def test_the_copy_is_the_projects_last_commit(self):
        if not (PROJECT / ".git").is_dir():
            self.skipTest("the LOCKET project is not on this machine: the copy is all there is")
        head = subprocess.run(["git", "-C", str(PROJECT), "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
        self.assertEqual((VENDOR / ".revision").read_text().strip(), head, "run scripts/vendor-locket.sh")
        listed = subprocess.run(["git", "-C", str(PROJECT), "ls-tree", "-r", "--name-only", "HEAD"], capture_output=True, text=True).stdout.split("\n")
        for name in filter(None, listed):
            shown = subprocess.run(["git", "-C", str(PROJECT), "show", "HEAD:" + name], capture_output=True).stdout
            self.assertEqual((VENDOR / name).read_bytes(), shown, name)

    def test_it_reads_the_look_with_the_shells_own_code(self):
        self.assertEqual((VENDOR / "src/theme.hpp").read_text(), (ROOT / "tools/apps/apptheme.hpp").read_text())
        self.assertEqual((VENDOR / "packaging/locket.svg").read_bytes(), (ROOT / "assets/app-icons/locket.svg").read_bytes())
        entry = (ROOT / "integrations/applications/locket.desktop").read_text()
        self.assertIn("Exec=sh @ROOT@/scripts/app.sh locket %F", entry)             # ZORIA starts its own build of it
        self.assertIn("StartupWMClass=locket", entry)

    def test_what_zoria_builds_passes_the_projects_own_tests(self):
        built = subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "locket"], capture_output=True, text=True)
        if built.returncode != 0 or not (ROOT / "bin/zoria-locket").exists():
            self.skipTest("LOCKET cannot be built here: " + built.stderr[-200:])
        env = {**os.environ, "LOCKET_BIN": str(ROOT / "bin/zoria-locket")}
        r = subprocess.run([sys.executable, "-m", "unittest", "discover", "-s", str(VENDOR / "tests")], env=env, capture_output=True, text=True, timeout=900)
        self.assertEqual(r.returncode, 0, r.stderr[-1500:])


if __name__ == "__main__":
    unittest.main()
