"""Terminal programs as applications (tools/helper/tapps.cpp), in folders of the test's own: never your entries."""
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MON = """[Desktop Entry]
Type=Application
Name=Mon "50%" $HOME
Name[pl]=Monitor
GenericName=System Monitor
Icon=mon
TryExec=mon
Exec=mon --all %F
Terminal=true
MimeType=text/plain;
Actions=Tree;

[Desktop Action Tree]
Name=Tree
Exec=mon --tree "a b"
"""
LOOK = ["#101010", "#eeeeee", "#ff8800", "#ff4040", "#ffcc00", "Test Mono"]


class TerminalApps(unittest.TestCase):
    def setUp(self):
        self.d = Path(tempfile.mkdtemp(prefix="Terminal apps "))
        self.sys, self.own = self.d / "sys/applications", self.d / "data/applications"
        for p in (self.d / "bin", self.sys):
            p.mkdir(parents=True)
        for n in ("mon", "alacritty"):
            (self.d / "bin" / n).write_text(f'#!/bin/sh\nfor a in "$@"; do printf "%s\\n" "$a"; done > "{self.d}/ran.tmp"; mv "{self.d}/ran.tmp" "{self.d}/ran"\n')
            (self.d / "bin" / n).chmod(0o755)
        (self.sys / "mon.desktop").write_text(MON)
        (self.sys / "win.desktop").write_text("[Desktop Entry]\nType=Application\nName=Win\nExec=mon\n")
        (self.sys / "gone.desktop").write_text("[Desktop Entry]\nType=Application\nName=Gone\nTryExec=no-such\nExec=no-such\nTerminal=true\n")
        self.env = {"PATH": f"{self.d}/bin:/usr/bin:/bin", "HOME": str(self.d), "XDG_DATA_HOME": str(self.d / "data"),
                    "XDG_DATA_DIRS": str(self.d / "sys"), "XDG_STATE_HOME": str(self.d / "state"), "LANG": "C.UTF-8"}

    def tearDown(self):
        shutil.rmtree(self.d, ignore_errors=True)

    def run_(self, *a, ok=True):
        r = subprocess.run([ROOT / "bin/zoria-helper", "tapps", *a], env=self.env, capture_output=True, text=True, timeout=20)
        self.assertEqual(r.returncode == 0, ok, (a, r.stderr))
        return r.stdout if ok else r.stderr

    def list(self):
        return {a["id"]: a for a in json.loads(self.run_("list"))["apps"]}

    def launch(self, entry, *files):
        ran = self.d / "ran"
        ran.unlink(missing_ok=True)
        subprocess.run(["desktop-file-validate", entry], check=True)
        subprocess.run(["gio", "launch", entry, *files], env=self.env, check=True, timeout=10)
        for _ in range(100):
            if ran.exists():
                return ran.read_text().splitlines()
            subprocess.run(["sleep", "0.02"])
        self.fail("nothing started")

    def test_on_is_a_window_of_its_own_and_off_leaves_nothing(self):
        self.assertEqual([(i, a["on"], a["comment"]) for i, a in self.list().items()], [("mon", False, "System Monitor")])
        self.run_("on", "mon")
        self.assertTrue(self.list()["mon"]["on"])
        self.assertEqual((self.sys / "mon.desktop").read_text(), MON)
        e = (self.own / "mon.desktop").read_text()
        for line in ("Name[pl]=Monitor", "Icon=mon", "MimeType=text/plain;", "Terminal=false", "StartupWMClass=mon"):
            self.assertIn(line, e.splitlines())
        self.assertNotIn("Terminal=true", e)
        argv = self.launch(self.own / "mon.desktop", "/tmp/a b.txt")
        self.assertEqual(argv, ["--config-file", str(self.d / "state/zoria/terminal-apps.toml"), "--class", "mon", "--title", 'Mon "50%" $HOME',
                                "-o", "window.dynamic_title=false", "-e", "mon", "--all", "/tmp/a b.txt"])
        self.run_("on", "mon")                                          # twice is once
        self.assertEqual((self.own / "mon.desktop").read_text(), e)
        self.run_("off", "mon")
        self.assertEqual(list(self.own.iterdir()), [])
        self.assertFalse(self.list()["mon"]["on"])

    def test_an_entry_of_yours_is_kept_and_put_back(self):
        self.own.mkdir(parents=True)
        yours = MON.replace("--all", "--mine")
        (self.own / "mon.desktop").write_text(yours)
        self.run_("off", "mon", ok=False)                                # not ours: not taken out
        self.assertEqual((self.own / "mon.desktop").read_text(), yours)
        self.run_("on", "mon")
        self.assertIn("--mine", self.launch(self.own / "mon.desktop"))
        self.run_("on", "mon")
        self.run_("look", *LOOK)
        self.run_("off", "mon")
        self.assertEqual((self.own / "mon.desktop").read_text(), yours)

    def test_one_added_by_name_and_command(self):
        self.run_("add", "Mój dysk", "mon 'a b' \"$HOME\" 100% c\\d")
        (ident, app), = [(i, a) for i, a in self.list().items() if a["own"]]
        self.assertEqual(app["name"], "Mój dysk")
        self.assertEqual(self.launch(self.own / f"{ident}.desktop")[-6:], ["-e", f"{self.d}/bin/mon", "a b", "$HOME", "100%", "c\\d"])
        self.assertIn("already", self.run_("add", "Mój dysk", "mon", ok=False))
        self.assertIn("no-such", self.run_("add", "Other", "no-such", ok=False))
        for name, cmd in (("", "mon"), ("A\nExec=x", "mon"), ("A", ""), ("A", "mon 'x"), ("A", "mon\nx"), ("A", "")):
            self.run_("add", name, cmd, ok=False)
        if (ROOT / "bin/zoria-weles").exists():                           # the editor's list and `zoria tapp` know it by the same name
            names = subprocess.run([ROOT / "bin/zoria-weles", "--tui-app", "list"], env={**self.env, "QT_QPA_PLATFORM": "offscreen"}, capture_output=True, text=True, timeout=20)
            self.assertEqual(names.stdout.splitlines(), ["Mój dysk"], names.stderr)
        self.run_("off", ident, ok=False)
        self.run_("remove", ident)
        self.assertEqual(list(self.own.iterdir()), [])

    def test_the_look_and_what_it_tidies(self):
        self.run_("on", "mon")
        old = '[Desktop Entry]\nType=Application\nX-Zoria-TUI=true\nName=Old\nExec="/usr/bin/alacritty" "--class" "zoria-tui-1" "-e" "/usr/bin/true"\n'
        (self.own / "zoria-tui-1.desktop").write_text(old)
        (self.own / "yours.desktop").write_text(old.replace("X-Zoria-TUI=true\n", ""))
        self.run_("look", *LOOK)
        toml = (self.d / "state/zoria/terminal-apps.toml").read_text()
        self.assertIn('background = "#101010"', toml)
        self.assertIn('family = "Test Mono"', toml)
        self.assertIn(f'"--config-file" "{self.d}/state/zoria/terminal-apps.toml" "--class" "zoria-tui-1"', (self.own / "zoria-tui-1.desktop").read_text())
        self.assertNotIn("--config-file", (self.own / "yours.desktop").read_text())
        self.assertTrue((self.own / "mon.desktop").exists())
        (self.sys / "mon.desktop").unlink()                                # taken off the machine: ours goes with it
        self.run_("look", *LOOK)
        self.assertEqual(sorted(f.name for f in self.own.iterdir()), ["yours.desktop", "zoria-tui-1.desktop"])
        self.run_("look", "red", *LOOK[1:], ok=False)

    def test_what_is_not_offered_is_refused(self):
        for ident in ("win", "gone", "missing", "../mon", "", "zoria-tui-1"):
            self.run_("on", ident, ok=False)
        self.assertFalse(self.own.exists())
        os.unlink(self.d / "bin/alacritty")
        self.env["PATH"] = f"{self.d}/bin"
        self.assertIn("Alacritty", self.run_("on", "mon", ok=False))

    def test_the_shell_starts_every_application_through_one_place(self):
        for f in [*ROOT.glob("modules/**/*.qml"), *ROOT.glob("services/*.qml")]:
            if f.name != "AppStart.qml":
                self.assertNotIn(".execute()", f.read_text(), f)


if __name__ == "__main__":
    unittest.main()
