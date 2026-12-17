"""DRAGNET and INDEX: their menu entries and icons (revish-helper app-entries), and the theme file the shell writes for
its own programs (tools/apps/apptheme.hpp, read here through SHELLAC's copy of it: bin/revish-music --debug-theme). GLOAM and GRINDER were set
aside as projects of their own (2026-12-09): the entries an earlier install wrote for them are taken away."""
import importlib.util
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests/shim"))
import app_entries  # noqa: E402

MUSIC = ROOT / "bin/revish-music"
DEFAULT = {
    "preset": "", "dark": True,
    "bg": "#0c0d0f", "bgAlt": "#121417", "bgRaised": "#1a1c1f", "surface": "#0c0d0f",
    "fg": "#e8ecf0", "fgDim": "#82868c", "fgFaint": "#4a4d52",
    "line": "#c9cdd2", "lineDim": "#2e3136",
    "accent": "#e8ecf0", "onAccent": "#0c0d0f", "critical": "#ff5f46", "amber": "#ffcd50", "live": "#e8ecf0",
    "font": "Iosevka Nerd Font", "fontDisplay": "Less Perfect DOS VGA", "fontSmall": 12, "fontNormal": 14, "fontLarge": 16,
    "radius": 0, "gap": 8, "pad": 10, "surfaceStyle": "hud", "uiScale": 100, "iconStyle": "theme", "iconTheme": "",
}


def theme(*args, env=None):
    out = subprocess.run([str(MUSIC), "--debug-theme", *args], capture_output=True, text=True, env=env, check=True).stdout.strip()
    return out if args else json.loads(out)


class Entries(unittest.TestCase):
    def test_install_names_the_checkout_and_remove_takes_it_all(self):
        with tempfile.TemporaryDirectory() as tmp, patch.dict(os.environ, {"XDG_DATA_HOME": tmp}):
            made = app_entries.install(Path("/opt/somewhere/revish"))
            self.assertEqual(len(made), 21)                      # + revish-settings.desktop (Settings as an application, 7.3)
            self.assertIn("revish-weles.desktop", app_entries.ENTRIES)
            action = (Path(tmp) / "nemo/actions/revish-nox.nemo_action").read_text()      # Send to NOX in Nemo (D40)
            for verb in ("lock", "unlock", "sign", "verify"):                   # LOCKET in Nemo: the script, by its full path
                lk = (Path(tmp) / f"nemo/actions/revish-locket-{verb}.nemo_action").read_text()
                self.assertIn(f'scripts/locket-files.sh" {verb} --notify -- %F', lk)
                self.assertNotIn("@SHELL@", lk)
            self.assertNotIn("@SHELL@", action)
            self.assertIn('Exec=sh "/opt/somewhere/revish/scripts/nox-send.sh" %F', action)
            self.assertIn("Icon-Name=revish-nox", action)
            self.assertTrue((Path(tmp) / "icons/hicolor/scalable/apps/revish-nox.svg").exists())
            for name, flag in (("revish-nox-summary", "--summarise"), ("revish-nox-rename", "--rename")):   # the quick verbs
                verb = (Path(tmp) / f"nemo/actions/{name}.nemo_action").read_text()
                self.assertIn(f'Exec=sh "/opt/somewhere/revish/scripts/nox-send.sh" {flag} %F', verb)
                self.assertIn("Selection=s", verb)
            icons = Path(tmp) / "icons/hicolor"
            assets = ROOT / "assets/app-icons"
            self.assertIn("Icon=revish-weles", (Path(tmp) / "applications/revish-weles.desktop").read_text())
            self.assertEqual((icons / "scalable/apps/revish-weles.svg").read_bytes(), (assets / "revish-weles.svg").read_bytes())
            self.assertEqual((icons / "32x32/apps/revish-weles.png").read_bytes(), (assets / "revish-weles-32.png").read_bytes())
            for name in app_entries.ENTRIES:
                text = (Path(tmp) / "applications" / name).read_text()
                self.assertNotIn("@ROOT@", text)
                self.assertIn("/opt/somewhere/revish", text)
            if shutil.which("desktop-file-validate"):
                out = subprocess.run(["desktop-file-validate", *map(str, (Path(tmp) / "applications").glob("*.desktop"))], capture_output=True, text=True)
                self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
            self.assertEqual(len(app_entries.remove()), 21)
            self.assertFalse(list(icons.rglob("revish-weles.*")))
            self.assertEqual(list((Path(tmp) / "applications").iterdir()), [])

    def test_the_app_ids_match_the_entries(self):
        # a window's app id names its entry: that is how the dock and the menus find the icon
        for script, entry in (("tools/apps/dragnet.cpp", "dragnet.desktop"), ("tools/apps/weles.cpp", "revish-weles.desktop")):
            src = (ROOT / script).read_text()
            app = entry.removesuffix(".desktop")
            self.assertTrue(f'setDesktopFileName("{app}")' in src or "setDesktopFileName(APP)" in src)
            self.assertIn("StartupWMClass=" + entry.split(".")[0], (ROOT / "integrations/applications" / entry).read_text())

    def test_every_icon_is_a_cat_on_black(self):
        for name in app_entries.ICONS:
            if name in ("revish.svg", "revish-files.svg", "revish-weles.svg"):
                continue
            svg = (ROOT / "assets/app-icons" / name).read_text()
            self.assertIn('viewBox="0 0 128 128"', svg)
            self.assertIn('<rect width="128" height="128" fill="#000000"/>', svg)
            self.assertIn('fill="#f6f5f4"', svg)                      # the cat


class Theme(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        built = subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "music"], capture_output=True, text=True)
        if built.returncode != 0 or not MUSIC.exists():
            raise unittest.SkipTest("revish-music cannot be built here: " + built.stderr[-200:])

    def test_load_takes_good_values_and_keeps_defaults_for_bad_ones(self):
        with tempfile.TemporaryDirectory() as tmp:
            env = {**os.environ, "XDG_STATE_HOME": tmp}
            self.assertEqual(theme(env=env), DEFAULT)                             # no file yet: the classic look
            (Path(tmp) / "revish").mkdir()
            (Path(tmp) / "revish/app-theme.json").write_text(json.dumps(
                {"bg": "#f4f6f8", "fg": "not a colour", "dark": False, "radius": 6.0, "font": "", "fontDisplay": "Inter"}))
            t = theme(env=env)
            self.assertEqual((t["bg"], t["fg"], t["dark"], t["radius"], t["font"], t["fontDisplay"]),
                             ("#f4f6f8", DEFAULT["fg"], False, 6, DEFAULT["font"], "Inter"))
            (Path(tmp) / "revish/app-theme.json").write_text("{ broken")
            self.assertEqual(theme(env=env), DEFAULT)

    def test_mix_and_rgba(self):
        self.assertEqual(theme("mix", "#000000", "#ffffff,0.5"), "#808080")
        self.assertEqual(theme("rgba", "#ff8000", "0.5"), "rgba(255, 128, 0, 0.5)")


if __name__ == "__main__":
    unittest.main()
