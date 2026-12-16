"""Private Kate preferences and both writers of KDE application colours."""
import configparser
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
HELPER = ROOT / "bin/revish-helper"


def luminance(value):
    rgb = [int(x)/255 for x in value.split(",")]
    return sum(weight * (v/12.92 if v <= .04045 else ((v+.055)/1.055)**2.4)
               for weight, v in zip((.2126, .7152, .0722), rgb))


class KateDialogs(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.base = Path(tmp.name)
        self.profile = self.base / "revish/profiles/native"
        self.profile.mkdir(parents=True)
        self.env = dict(PATH=os.environ["PATH"], HOME=tmp.name, XDG_CONFIG_HOME=tmp.name, XDG_DATA_HOME=tmp.name+"/data",
                        REVISH_COMPOSITOR="wayfire", REVISH_TEST="1", QT_QPA_PLATFORMTHEME="kde")

    def test_seed_once_without_changing_plasma(self):
        original = self.base / "katerc"
        content = "[KTextEditor Renderer]\nAuto Color Theme Selection=false\nColor Theme=ayu Dark\n[Other]\nKey=a=b\n"
        original.write_text(content)
        local = self.profile / "katerc"
        local.symlink_to(original)
        subprocess.run([HELPER,"profile","prepare","wayfire"], env=self.env, check=True, capture_output=True)
        self.assertFalse(local.is_symlink())
        self.assertEqual(local.read_text(), content.replace("false", "true"))
        self.assertEqual(original.read_text(), content)
        local.write_text(content)
        subprocess.run([HELPER,"profile","prepare","wayfire"], env=self.env, check=True, capture_output=True)
        self.assertEqual(local.read_text(), content)

    def check_colours(self):
        cfg = configparser.ConfigParser(interpolation=None)
        cfg.read(self.profile / "kdeglobals")
        for group in ("Window","View","Button","Selection","Tooltip"):
            section = cfg["Colors:"+group]
            bg = luminance(section["BackgroundNormal"])
            for key, value in section.items():
                if key.startswith("foreground"):
                    fg = luminance(value)
                    self.assertGreaterEqual((max(bg,fg)+.05)/(min(bg,fg)+.05),4.5,(group,key,value))
        return cfg

    def test_inherit_scaled_fonts_and_preserve_kate_settings(self):
        subprocess.run([HELPER,"profile","prepare","wayfire"], env=self.env, check=True, capture_output=True)
        kate = self.profile / "katerc"
        kate.write_text("[KTextEditor Renderer]\nText Font=Old,10\nText Font Features=keep\n[Other]\nText Font=unchanged\n")
        fonts = json.dumps({"theme.font":"Noto Sans", "theme.terminalFont":"JetBrains Mono",
                            "theme.fontNormal":16, "theme.fontSmall":12, "scale":1.25})
        subprocess.run([HELPER,"apply","app-presets","","",fonts],env=self.env,check=True)
        # Repainting the desktop must not reset the size or lose the fixed face.
        subprocess.run(["sh",ROOT/"scripts/theme-apply.sh","--font","Other","--bg","#202020",
                        "--fg","#eeeeee","--accent","#eeddaa"],env=self.env,check=True)
        cfg = self.check_colours()
        for key in ("font","menuFont","toolBarFont"):
            self.assertTrue(cfg["General"][key].startswith("Noto Sans,15,"))
        self.assertTrue(cfg["General"]["smallestReadableFont"].startswith("Noto Sans,11,"))
        self.assertTrue(cfg["General"]["fixed"].startswith("JetBrains Mono,15,"))
        self.assertIn("Text Font="+cfg["General"]["fixed"],kate.read_text())
        self.assertIn("Text Font Features=keep\n[Other]\nText Font=unchanged",kate.read_text())
        for version in ("gtk-3.0","gtk-4.0"):
            self.assertIn("Noto Sans 15",(self.profile/version/"settings.ini").read_text())
            self.assertIn('font-family: "Noto Sans"',(self.profile/version/"gtk.css").read_text())
        self.assertIn('fixed = "JetBrains Mono,15,',(self.profile/"qt6ct/qt6ct.conf").read_text())

    def test_independent_preset_fonts_and_legacy_kate_link(self):
        original = self.base / "katerc"
        original.write_text("[KTextEditor Renderer]\nText Font=Keep,12\n")
        (self.profile/"katerc").symlink_to(original)
        fonts = json.dumps({"theme.font":"Noto Sans","theme.terminalFont":"Source Code Pro","theme.fontNormal":16})
        for qt,gtk,ui,mono,gtkfont in [
            ("ATTACHE","VESPER","BlexMono Nerd Font,10","BlexMono Nerd Font Mono,10","Inter 10"),
            ("","ATTACHE","Noto Sans,12","Source Code Pro,12","BlexMono Nerd Font 10"),
            ("","","Noto Sans,12","Source Code Pro,12","Noto Sans 12")]:
            subprocess.run([HELPER,"apply","app-presets",qt,gtk,fonts],env=self.env,check=True)
            cfg = self.check_colours()
            self.assertTrue(cfg["General"]["font"].startswith(ui+","))
            self.assertTrue(cfg["General"]["fixed"].startswith(mono+","))
            self.assertIn(gtkfont,(self.profile/"gtk-4.0/settings.ini").read_text())
        self.assertTrue((self.profile/"katerc").is_symlink())
        self.assertIn("Text Font=Keep,12", original.read_text())

    def test_builtins(self):
        for name in json.loads((ROOT/"presets/index.json").read_text()):
            with self.subTest(preset=name):
                subprocess.run([HELPER,"apply","app-presets",name,""], env=self.env, check=True, capture_output=True)
                self.check_colours()

    def test_live_colours(self):
        (self.profile/"kdeglobals").write_text("[KDE]\nwidgetStyle=Fusion\n[KDE]\ncontrast=5\n")
        for color in ("#17181a","#777777","#eeeeee"):
            subprocess.run(["sh",ROOT/"scripts/theme-apply.sh","--bg",color,"--fg",color,"--accent",color],
                           env=self.env,check=True)
            self.assertEqual(self.check_colours()["KDE"]["contrast"],"5")


if __name__ == "__main__":
    unittest.main()
