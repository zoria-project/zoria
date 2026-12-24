"""The parts left out by the installer (ROADMAP 10; ~/.config/zoria/parts-out) reach the session's build and the app
launcher: scripts/build-apps.sh --chosen builds none of them, and scripts/app.sh says how to add one back."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
APPS = ["weles", "index", "lacquer", "locket", "trawl", "nox", "siphon", "strata", "scrim", "sysadmin", "wpenguins", "raven", "cart"]


class Chosen(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        (self.tmp / "config/zoria").mkdir(parents=True)
        self.env = {k: v for k, v in os.environ.items() if not k.startswith(("ZORIA_", "REVISH_", "ZAIAC_"))}
        self.env.update(ZORIA_BASE_CONFIG_HOME=str(self.tmp / "config"), XDG_RUNTIME_DIR=str(self.tmp))

    def left_out(self, *names):
        (self.tmp / "config/zoria/parts-out").write_text("".join(n + "\n" for n in names))

    def test_the_session_build_skips_what_was_left_out(self):
        self.left_out(*[a for a in APPS if a != "cart"])
        out = self.tmp / "bin"
        r = subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--chosen", str(out)], env=self.env, capture_output=True, text=True, timeout=900)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(sorted(p.name for p in out.iterdir()), ["zoria-cart", "zoria-portal"])   # only the part still in, and the portal (no part: every desktop asks it)

    def test_a_program_left_out_says_how_to_add_it(self):
        root = self.tmp / "root"
        (root / "scripts").mkdir(parents=True)
        shutil.copy(ROOT / "scripts/app.sh", root / "scripts")
        stub = self.tmp / "stub"
        stub.mkdir()
        (stub / "notify-send").write_text(f'#!/bin/sh\nprintf "%s|" "$@" > "{self.tmp}/notified"\n')
        (stub / "notify-send").chmod(0o755)
        self.env["PATH"] = f"{stub}:{self.env['PATH']}"
        self.left_out("trawl")
        r = subprocess.run(["sh", str(root / "scripts/app.sh"), "dragnet"], env=self.env, capture_output=True, text=True, timeout=30)
        self.assertEqual(r.returncode, 1)
        self.assertIn("TRAWL was left out of this installation: ./install.sh --parts adds it", r.stderr)
        self.assertIn("TRAWL LEFT OUT", (self.tmp / "notified").read_text())
        self.left_out()
        r = subprocess.run(["sh", str(root / "scripts/app.sh"), "dragnet"], env=self.env, capture_output=True, text=True, timeout=30)
        self.assertIn("is not built", r.stderr)                                       # in, only not built: as before


if __name__ == "__main__":
    unittest.main()
