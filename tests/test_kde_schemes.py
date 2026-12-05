"""revish-helper palette and KDE's colour schemes: every installed scheme is listed with the colours a preview needs (the
user's own file wins over the system's of the same name, KDE's active one is marked, an ini line without a value does not
break the reading), and one scheme file becomes the shell's palette roles."""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "bin/revish-helper"

DARK = """[ColorEffects:Disabled]
Animated[$d]
[Colors:Window]
BackgroundNormal=20,22,24
ForegroundNormal=230,230,230
[Colors:View]
BackgroundNormal=12,13,14
ForegroundNormal=240,240,240
DecorationFocus=61,174,233
[Colors:Selection]
BackgroundNormal=61,174,233
ForegroundNormal=255,255,255
[General]
Name=Night Ink
[WM]
activeBackground=30,32,34
activeForeground=250,250,250
"""
LIGHT = """[Colors:Window]
BackgroundNormal=239,240,241
ForegroundNormal=35,38,39
[General]
Name=Paper
"""


class KdeSchemes(unittest.TestCase):
    def run_tool(self, *args, env):
        subprocess.run(["sh", str(ROOT / "scripts/build-helper.sh"), "--if-stale"], check=True, capture_output=True)
        out = subprocess.run([str(TOOL), "palette", *args], env=env, capture_output=True, text=True, timeout=30)
        self.assertEqual(out.returncode, 0, out.stderr)
        return json.loads(out.stdout)

    def test_list_preview_and_import(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            user, system = tmp / "data/color-schemes", tmp / "sys/color-schemes"
            user.mkdir(parents=True)
            system.mkdir(parents=True)
            (user / "NightInk.colors").write_text(DARK)
            (system / "NightInk.colors").write_text(LIGHT)              # the user's file of the same name wins
            (system / "Paper.colors").write_text(LIGHT)
            (system / "notes.txt").write_text("not a scheme")
            (tmp / "config").mkdir()
            (tmp / "config/kdeglobals").write_text("[General]\nColorScheme=Paper\n")
            env = dict(os.environ, XDG_DATA_HOME=str(tmp / "data"), XDG_DATA_DIRS=str(tmp / "sys"), XDG_CONFIG_HOME=str(tmp / "config"))

            schemes = self.run_tool("--schemes", env=env)
            self.assertEqual([s["name"] for s in schemes], ["Night Ink", "Paper"])
            ink, paper = schemes
            self.assertTrue(ink["dark"])
            self.assertFalse(paper["dark"])
            self.assertEqual((ink["current"], paper["current"]), (False, True))
            self.assertEqual(ink["file"], str(user / "NightInk.colors"))
            self.assertEqual((ink["preview"]["window"], ink["preview"]["selection"], ink["preview"]["title"]), ("#141618", "#3daee9", "#1e2022"))
            for key in ("view", "viewText", "selectionText", "button", "titleText", "focus", "negative", "positive"):
                self.assertRegex(ink["preview"][key], r"^#[0-9a-f]{6}$", key)

            pal = self.run_tool("--scheme", ink["file"], env=env)
            self.assertEqual((pal["theme.bg"], pal["theme.accent"], pal["theme.onAccent"]), ("#141618", "#3daee9", "#ffffff"))
            self.assertEqual(pal["_source"], "KDE colour scheme Night Ink")


if __name__ == "__main__":
    unittest.main()
