#!/usr/bin/env python3
"""rc beside fish (integrations/rc/zoria.rc): the same commands, and $ZORIA_FS found the same way.

    python3 tests/test_rc.py

Run in rc only where an rc is installed (Plan 9's from plan9port or 9base, or Byron Rakitzis's); without one only the
file itself is checked.
"""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RC = ROOT / "integrations/rc/zoria.rc"
FISH = ROOT / "integrations/fish/conf.d/zoria.fish"


def find_rc():
    for c in ("rc", "/usr/lib/plan9/bin/rc", "/opt/plan9port/bin/rc", "/usr/lib/9base/bin/rc", "/opt/plan9/bin/rc", "/usr/local/plan9/bin/rc"):
        p = shutil.which(c) if "/" not in c else (c if os.access(c, os.X_OK) else None)
        if p:
            return p
    return None


class Rc(unittest.TestCase):
    def test_same_commands_as_fish(self):
        fish = set(re.findall(r"^function (\w+)", FISH.read_text(), re.M)) - {"lavalamp"}
        rc = set(re.findall(r"^fn (\w+)", RC.read_text(), re.M))
        self.assertEqual(fish, rc)

    def test_portable(self):
        text = "\n".join(line for line in RC.read_text().splitlines() if not line.lstrip().startswith("#"))
        for word in ("return", "else", "local", "switch"):       # not in every rc
            self.assertNotRegex(text, rf"(?<![\w./-]){word}\b(?![./-])", word)
        self.assertNotIn("((", text)        # Plan 9's rc takes no parenthesised group in a condition: braces, {a || b}

    @unittest.skipUnless(find_rc(), "no rc installed")
    def test_in_rc(self):
        rc = find_rc()
        with tempfile.TemporaryDirectory() as tmp:
            home = Path(tmp)
            # the installer's link names the checkout; the command is its bin/zoriafs (`zoriafs cli`, ROADMAP 8.5),
            # so no fish is needed: here a stand-in that says what it was given
            checkout = home / "checkout"
            (checkout / "scripts").mkdir(parents=True)
            (checkout / "bin").mkdir()
            script = checkout / "scripts/zoria.fish"
            script.write_text("#!/usr/bin/env fish\n")
            script.chmod(0o755)
            daemon = checkout / "bin/zoriafs"
            daemon.write_text("#!/bin/sh\necho \"$*\"\n")
            daemon.chmod(0o755)
            cli = home / ".local/bin/zoria"
            cli.parent.mkdir(parents=True)
            cli.symlink_to(script)
            base = {"HOME": str(home), "PATH": "/usr/bin:/bin", "XDG_RUNTIME_DIR": str(home / "run")}
            tree = Path(rc).resolve().parent.parent              # plan9port's rc reads $PLAN9/rcmain first, and stops without it
            if (tree / "rcmain").is_file():
                base["PLAN9"] = str(tree)

            def run(script, **env):
                out = subprocess.run([rc, "-c", f". {RC}; {script}"], env={**base, **env}, capture_output=True, text=True, timeout=20)
                return out.stdout.strip(), out.stderr.strip()

            self.assertEqual(run("echo $ZORIA_FS $ZAIAC_FS")[0], f"{home}/run/zoria {home}/run/zoria")
            self.assertEqual(run("echo $ZORIA_FS", ZAIAC_FS="/old")[0], "/old")
            self.assertEqual(run("echo $ZORIA_FS", ZORIA_FS="/mine", ZAIAC_FS="/old")[0], "/mine")
            self.assertEqual(run("echo $ZORIA_FS", ZORIA_FS_MOUNT="/m")[0], "/m")
            self.assertEqual(run("zoria ls win")[0], "cli ls win")
            self.assertEqual(run("zaiac stat")[0], "cli stat")
            self.assertEqual(run("plumb a b; styx c")[0], "cli styx a b\ncli styx c")
            # with no link, the package's zoriafs is next: where ZORIA is installed that is the real program, which
            # would start its server and mount it under the test's runtime folder (2026-12-19, the Victus), so the
            # "not found" end is checked only where no package is
            if any(Path(p).exists() for p in ("/usr/bin/zoria", "/usr/share/zoria/bin/zoriafs")):
                return
            cli.unlink()
            out, err = run("zoria stat")
            self.assertEqual(out, "")
            self.assertIn("not found", err)


if __name__ == "__main__":
    unittest.main()
