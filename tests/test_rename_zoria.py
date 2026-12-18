"""scripts/rename-to-zoria.sh (ROADMAP 75, stage 3) in a made-up home laid out like one where ReviSH ran (and one where ZAIAC did): the folders
move and links with the old names stay, the profiles' own folders too; the marked parts are re-marked and backed up;
the menu entries, icons and Nemo actions of the old name are put aside (a stranger's are not); a second run changes
nothing; a folder under both names is left alone; --checkout refuses while something runs from the checkout.

    python3 -m unittest tests/test_rename_zoria.py
"""
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SCRIPT = ROOT / "scripts/rename-to-zoria.sh"


class RenameToZoria(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="zoria-rename-")
        self.home = Path(self.tmp.name)
        h = self.home
        for d in [".config/revish/profiles/native/revish", ".config/revish/profiles/labwc/revish", ".local/state/revish/native/revish/strata",
                  ".local/share/revish/wayfire-plugins", ".cache/revish/covers", ".config/hypr", ".local/share/applications",
                  ".local/share/icons/hicolor/scalable/apps", ".local/share/nemo/actions", ".config/revish/profiles/native/fish/conf.d"]:
            (h / d).mkdir(parents=True, exist_ok=True)
        (h / ".config/revish/preset").write_text("ghost\n")
        (h / ".local/state/revish/native/revish/strata/duties.json").write_text("[]\n")
        (h / ".config/hypr/hyprland.lua").write_text("-- mine\n-- >>> revish (the ReviSH shell)\npcall(require, \"revish\")\n-- <<< revish\n-- mine too\n")
        (h / ".config/wayfire.ini").write_text("[core]\n# >>> revish (generated)\nx = 1\n# <<< revish\n")
        (h / ".local/share/applications/revish-files.desktop").write_text("[Desktop Entry]\nExec=sh /x/scripts/app.sh files %u\n")
        (h / ".local/share/applications/revish-someone.desktop").write_text("[Desktop Entry]\nExec=someone\n")   # not ours
        (h / ".local/share/icons/hicolor/scalable/apps/revish-files.svg").write_text("<svg/>")
        (h / ".local/share/nemo/actions/revish-raven.nemo_action").write_text("Exec=sh /x/scripts/raven-send.sh %F\n")
        (h / ".config/revish/profiles/native/fish/conf.d/revish-colors.fish").write_text("set -g x 1\n")
        (h / ".local/share/color-schemes").mkdir(parents=True, exist_ok=True)
        for scheme in ("ReviSH-Live", "ZAIAC-Live", "ZORIA-Live", "MyOwn"):
            (h / f".local/share/color-schemes/{scheme}.colors").write_text("[General]\n")
        self.env = {"HOME": str(h), "PATH": os.environ["PATH"]}

    def tearDown(self):
        self.tmp.cleanup()

    def run_it(self, *args):
        return subprocess.run(["sh", str(SCRIPT), *args], env=self.env, capture_output=True, text=True, timeout=30)

    def test_moves_relinks_remarks(self):
        h = self.home
        r = self.run_it()
        self.assertEqual(r.returncode, 0, r.stderr)
        for base in [".config", ".local/state", ".local/share", ".cache"]:
            self.assertTrue((h / base / "zoria").is_dir() and not (h / base / "zoria").is_symlink(), base)
            self.assertEqual(os.readlink(h / base / "revish"), "zoria", base)
        # the profiles' own folders, and what is in them, under the new name and through the old paths
        self.assertEqual((h / ".config/zoria/preset").read_text(), "ghost\n")
        self.assertEqual(os.readlink(h / ".config/zoria/profiles/native/revish"), "zoria")
        self.assertTrue((h / ".config/zoria/profiles/labwc/zoria").is_dir())
        self.assertEqual((h / ".local/state/zoria/native/zoria/strata/duties.json").read_text(), "[]\n")
        self.assertEqual((h / ".local/state/revish/native/revish/strata/duties.json").read_text(), "[]\n")
        # marked parts: only the marks change; the user's own lines stay
        lua = (h / ".config/hypr/hyprland.lua").read_text()
        self.assertIn("-- >>> zoria (the ReviSH shell)\n", lua)
        self.assertIn("-- <<< zoria\n", lua)
        self.assertIn("-- mine\n", lua)
        self.assertIn("-- mine too\n", lua)
        self.assertIn("# >>> zoria (generated)", (h / ".config/wayfire.ini").read_text())
        backups = list((h / ".config/zoria/migration-backups").glob("rename-zoria-*"))
        self.assertEqual(len(backups), 1)
        b = backups[0]
        self.assertIn(">>> revish", (b / "marked/.config/hypr/hyprland.lua").read_text())
        # ours put aside, a stranger's kept
        self.assertFalse((h / ".local/share/applications/revish-files.desktop").exists())
        self.assertTrue((b / "aside/.local/share/applications/revish-files.desktop").exists())
        self.assertTrue((h / ".local/share/applications/revish-someone.desktop").exists())
        self.assertFalse((h / ".local/share/icons/hicolor/scalable/apps/revish-files.svg").exists())
        self.assertFalse((h / ".local/share/nemo/actions/revish-raven.nemo_action").exists())
        self.assertFalse((h / ".config/zoria/profiles/native/fish/conf.d/revish-colors.fish").exists())
        schemes = sorted(p.name for p in (h / ".local/share/color-schemes").iterdir())
        self.assertEqual(schemes, ["MyOwn.colors", "ZORIA-Live.colors"], "the earlier live schemes go aside, the rest stay")
        # again: nothing to do, nothing said
        again = self.run_it()
        self.assertEqual(again.returncode, 0)
        self.assertEqual(again.stdout.strip(), "")
        self.assertEqual(len(list((h / ".config/zoria/migration-backups").glob("rename-zoria-*"))), 1)

    def test_zaiac_with_a_revish_link(self):
        """Laid out as ZAIAC's own migration left it (2026-12-10): zaiac the folder, revish a link to it."""
        import shutil
        h = Path(tempfile.mkdtemp(prefix="zoria-rename-z-"))
        self.addCleanup(shutil.rmtree, h)
        for base in [".config", ".local/state", ".local/share", ".cache"]:
            (h / base / "zaiac").mkdir(parents=True)
            os.symlink("zaiac", h / base / "revish")
        (h / ".config/zaiac/preset").write_text("ghost\n")
        (h / ".config/zaiac/profiles/native/zaiac").mkdir(parents=True)
        os.symlink("zaiac", h / ".config/zaiac/profiles/native/revish")
        (h / ".config/hypr").mkdir(parents=True)
        (h / ".config/hypr/hyprland.lua").write_text("-- >>> zaiac\nx\n-- <<< zaiac\n")
        (h / ".local/share/applications").mkdir(parents=True)
        (h / ".local/share/applications/zaiac-files.desktop").write_text("[Desktop Entry]\nExec=sh /x/scripts/app.sh files %u\n")
        r = subprocess.run(["sh", str(SCRIPT)], env={"HOME": str(h), "PATH": os.environ["PATH"]}, capture_output=True, text=True, timeout=30)
        self.assertEqual(r.returncode, 0, r.stderr)
        for base in [".config", ".local/state", ".local/share", ".cache"]:
            self.assertTrue((h / base / "zoria").is_dir() and not (h / base / "zoria").is_symlink(), base)
            self.assertEqual(os.readlink(h / base / "zaiac"), "zoria", base)
            self.assertEqual(os.readlink(h / base / "revish"), "zoria", base)      # pointed at zoria itself
        self.assertEqual((h / ".config/revish/preset").read_text(), "ghost\n")
        self.assertEqual(os.readlink(h / ".config/zoria/profiles/native/zaiac"), "zoria")
        self.assertEqual(os.readlink(h / ".config/zoria/profiles/native/revish"), "zoria")
        self.assertEqual((h / ".config/hypr/hyprland.lua").read_text(), "-- >>> zoria\nx\n-- <<< zoria\n")
        self.assertFalse((h / ".local/share/applications/zaiac-files.desktop").exists())
        again = subprocess.run(["sh", str(SCRIPT)], env={"HOME": str(h), "PATH": os.environ["PATH"]}, capture_output=True, text=True, timeout=30)
        self.assertEqual(again.stdout.strip(), "")

    def test_the_shells_settings_follow_its_id(self):
        """Quickshell's state was under the md5 of the path to shell.qml: the newest of the paths the shell ran from moves
        to the id shell.qml names (zoria), a link stays; a zoria folder the shell made first goes aside, once."""
        import hashlib, shutil, time
        h = Path(tempfile.mkdtemp(prefix="zoria-rename-s-"))
        self.addCleanup(shutil.rmtree, h)
        key = lambda p: hashlib.md5(f"{p}/shell.qml".encode()).hexdigest()
        bs = h / ".local/state/revish/native/quickshell/by-shell"
        old, older, stranger = key(h / ".config/quickshell/revish"), key(h / ".config/quickshell/re-v1"), "0" * 32
        for k, text in [(older, '{"a": 0}'), (old, '{"config.dockPins": ["zoria-files"]}'), (stranger, '{"b": 1}')]:
            (bs / k).mkdir(parents=True)
            (bs / k / "settings.json").write_text(text)
            time.sleep(0.02) if k != stranger else None
        os.utime(bs / older / "settings.json", (1, 1))
        (bs / "zoria").mkdir()                                         # the shell started once with the new shell.qml
        (bs / "zoria/settings.json").write_text("{}")
        env = {"HOME": str(h), "PATH": os.environ["PATH"]}
        r = subprocess.run(["sh", str(SCRIPT)], env=env, capture_output=True, text=True, timeout=30)
        self.assertEqual(r.returncode, 0, r.stderr)
        z = h / ".local/state/zoria/native/quickshell/by-shell"
        self.assertEqual((z / "zoria/settings.json").read_text(), '{"config.dockPins": ["zoria-files"]}')
        self.assertEqual(os.readlink(z / old), "zoria")
        self.assertEqual((z / older / "settings.json").read_text(), '{"a": 0}')        # older: left where it was
        self.assertTrue((z / stranger).is_dir() and not (z / stranger).is_symlink())    # not a path the shell ran from
        aside = list((h / ".config/zoria/migration-backups").glob("rename-zoria-*/aside/.local/state/zoria/native/quickshell/by-shell/zoria"))
        self.assertEqual(len(aside), 1)
        self.assertEqual((aside[0] / "settings.json").read_text(), "{}")
        (z / "zoria/settings.json").write_text('{"later": 1}')                          # used since: never replaced again
        again = subprocess.run(["sh", str(SCRIPT)], env=env, capture_output=True, text=True, timeout=30)
        self.assertEqual(again.stdout.strip(), "")
        self.assertEqual((z / "zoria/settings.json").read_text(), '{"later": 1}')

    def test_both_names_merged(self):
        h = self.home
        (h / ".cache/zoria/helper-build").mkdir(parents=True)        # a build made it before the rename ran
        (h / ".local/share/zoria/wayfire-plugins").mkdir(parents=True)
        r = self.run_it()
        self.assertEqual(os.readlink(h / ".cache/revish"), "zoria")     # nothing in both: it all moved in
        self.assertTrue((h / ".cache/zoria/covers").is_dir() and (h / ".cache/zoria/helper-build").is_dir())
        self.assertIn("left as they are: wayfire-plugins", r.stdout)     # a name in both: nothing moves over it
        self.assertTrue((h / ".local/share/revish").is_dir() and not (h / ".local/share/revish").is_symlink())
        self.assertTrue((h / ".local/share/revish/wayfire-plugins").is_dir())

    def test_checkout_refused_while_running(self):
        h = self.home
        co = h / ".config/quickshell/revish"
        co.mkdir(parents=True)
        p = subprocess.Popen(["sleep", "30"], cwd=co)
        try:
            r = self.run_it("--checkout")
            self.assertEqual(r.returncode, 1)
            self.assertTrue(co.is_dir() and not co.is_symlink())
        finally:
            p.kill()
            p.wait()
        r = self.run_it("--checkout")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(os.readlink(co), "zoria")

    def test_web_apps_made_under_zaiac_take_the_zoria_name(self):
        h = self.home
        (h / ".local/share/zaiac/webapps/mail/chrome").mkdir(parents=True)
        (h / ".local/share/icons/zaiac-webapps").mkdir(parents=True)
        (h / ".local/share/icons/zaiac-webapps/mail.ico").write_bytes(b"ico")
        apps = h / ".local/share/applications"
        (apps / "zaiac-webapp-mail.desktop").write_text(
            "[Desktop Entry]\nType=Application\nName=Mail\nExec=\"/usr/bin/firefox\" --no-remote --profile \"%s/.local/share/zaiac/webapps/mail\" "
            "--name zaiac-webapp-mail --class zaiac-webapp-mail \"https://mail.example\"\nIcon=%s/.local/share/icons/zaiac-webapps/mail.ico\n"
            "StartupWMClass=zaiac-webapp-mail\nX-ZAIAC-WebApp=https://mail.example\n" % (h, h))
        (apps / "zaiac-webapp-other.desktop").write_text("[Desktop Entry]\nExec=other\n")        # not one of ours: left
        r = self.run_it()
        self.assertEqual(r.returncode, 0, r.stderr)
        new = (apps / "zoria-webapp-mail.desktop").read_text()
        self.assertFalse((apps / "zaiac-webapp-mail.desktop").exists())
        self.assertIn('--profile "%s/.local/share/zoria/webapps/mail"' % h, new)
        self.assertIn("Icon=%s/.local/share/icons/zoria-webapps/mail.ico" % h, new)
        self.assertIn("X-ZORIA-WebApp=https://mail.example", new)
        self.assertTrue((h / ".local/share/zoria/webapps/mail/chrome").is_dir())
        self.assertEqual((h / ".local/share/icons/zoria-webapps/mail.ico").read_bytes(), b"ico")
        self.assertEqual(os.readlink(h / ".local/share/icons/zaiac-webapps"), "zoria-webapps")
        self.assertTrue((apps / "zaiac-webapp-other.desktop").exists())
        self.assertTrue(list(h.glob(".config/zoria/migration-backups/*/aside/.local/share/applications/zaiac-webapp-mail.desktop")))
        self.assertEqual(self.run_it().stdout, "")                                              # once

    def test_the_login_entry_renames_before_it_reads_the_preset(self):
        # a machine that had ZAIAC logs in to ZORIA first: the preset chosen there is read from where it moved, and no
        # zoria folder is made beside the zaiac one before the move (scripts/start-session.sh)
        text = (ROOT / "scripts/start-session.sh").read_text()
        rename = text.index('scripts/rename-to-zoria.sh"')
        self.assertLess(rename, text.index('preset=$(cat "$cfg/zoria/preset"'))
        self.assertLess(rename, text.index('mkdir'))
        self.assertIn('[ -n "${ZORIA_TEST:-}" ] || sh "$root/scripts/rename-to-zoria.sh"', text)
        labwc = (ROOT / "scripts/labwc-session.sh").read_text()
        self.assertLess(labwc.index('scripts/rename-to-zoria.sh"'), labwc.index("profile prepare") if "profile prepare" in labwc else len(labwc))


if __name__ == "__main__":
    unittest.main()
