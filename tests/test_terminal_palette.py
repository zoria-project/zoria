import json
import os
import subprocess
import tempfile
from pathlib import Path
import re
import shutil
import sys
import tomllib
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tests/shim"))
from terminal_palette import contrast, palette, osc, toml, fish, foot, kitty
import terminal_include
from alacritty_import import update


class PaletteTests(unittest.TestCase):
    def test_independent_console_profiles_and_export(self):
        root = Path(__file__).resolve().parents[1]
        profiles = json.loads((root / "assets/terminal-palettes.json").read_text())
        for name, seeds in profiles.items():
            with self.subTest(profile=name):
                p = palette(*seeds)
                for color in p["normal"] + p["bright"] + p["dimColors"]:
                    self.assertGreaterEqual(contrast(color, p["background"]), 4.5)
        with tempfile.TemporaryDirectory() as tmp:
            env = dict(os.environ, XDG_CONFIG_HOME=tmp, REVISH_BASE_CONFIG_HOME=tmp, REVISH_COMPOSITOR="kwin")
            (Path(tmp) / "fish").mkdir()
            (Path(tmp) / "alacritty").mkdir()
            args = ["sh", str(root / "scripts/theme-apply.sh"), "--alacritty", "--fish",
                    "--bg", "#f4f6f8", "--fg", "#18232d", "--accent", "#b8dcf5"]
            for key, value in zip(("bg", "fg", "accent", "critical", "amber"), ["#0c0c0c", "#cccccc", "#61a8f2", "#e76b70", "#e5c35c"]):      # any five colours: the console's own, apart from the desktop's
                args.extend(["--terminal-" + key, value])
            subprocess.run(args, env=env, capture_output=True, check=True)
            actual = tomllib.loads((Path(tmp) / "alacritty/revish.toml").read_text())
            self.assertEqual(actual["colors"]["primary"]["background"], "#0c0c0c")
            self.assertEqual(actual["colors"]["primary"]["foreground"], "#cccccc")
            self.assertIn("cccccc", (Path(tmp) / "fish/conf.d/revish-colors.fish").read_text())

    def test_all_preset_palettes(self):
        root = Path(__file__).resolve().parents[1] / "presets"
        count = 0
        files = [root / f"{key}.json" for key in json.loads((root / "index.json").read_text())] + sorted((root / "variants").glob("*.json"))
        for path in files:                                                   # the families and the former sub-presets (D33)
            preset = json.loads(path.read_text())
            block = preset["name"] + '"'
            values = {k[6:]: v for k, v in preset["values"].items() if k.startswith("theme.") and re.fullmatch(r"#[0-9a-fA-F]{6}", str(v))}
            if not all(k in values for k in ("bg", "fg", "accent")):
                continue
            count += 1
            p = palette(values["bg"], values["fg"], values["accent"],
                        values.get("critical", "#ff5f46"), values.get("amber", "#ffcd50"))
            with self.subTest(preset=block.split('"')[0]):
                for color in p["normal"] + p["bright"] + p["dimColors"] + [p["foreground"], p["dim"]]:
                    self.assertGreaterEqual(contrast(color, p["background"]), 4.5)
                self.assertGreaterEqual(contrast(p["onSelection"], p["selection"]), 4.5)
                config = tomllib.loads(toml(p))["colors"]
                for role in (config["search"]["matches"], config["search"]["focused_match"],
                             config["hints"]["start"], config["hints"]["end"], config["footer_bar"], config["line_indicator"]):
                    self.assertGreaterEqual(contrast(role["foreground"], role["background"]), 4.5)
                self.assertNotEqual(p["normal"][2], p["normal"][5])
                self.assertNotEqual(p["normal"][4], p["normal"][6])
        self.assertGreaterEqual(count, 12)

    def test_same_palette_in_both_terminal_formats(self):
        p = palette("#f4f6f8", "#18232d", "#b8dcf5", "#ff5f46", "#3375a8")
        config = tomllib.loads(toml(p))["colors"]
        stream = osc(p)
        for i, color in enumerate(list(config["normal"].values()) + list(config["bright"].values())):
            self.assertIn(f"\x1b]4;{i};{color}\x07", stream)
        self.assertIn(f'\x1b]11;{config["primary"]["background"]}\x07', stream)

    def test_alpha_and_invalid_inputs(self):
        p = palette("#88f4f6f8", "#18232d", "#b8dcf5", "#ff5f46", "#3375a8")
        self.assertEqual(p["background"], "#f4f6f8")
        with self.assertRaises(ValueError):
            palette("#123;bad", "#ffffff", "#ffffff", "#ff0000", "#ffff00")


class ImportTests(unittest.TestCase):
    def test_preserves_multiline_imports_and_unrelated_settings(self):
        original = '''# User configuration
[general]
import = [
  "one.toml",
  "two.toml", # existing theme
]
[font]
size = 12.5
[colors.primary]
background = "#000000"
[window]
opacity = 0.9
'''
        result = update(original, "/tmp/custom-config/alacritty/revish.toml")
        config = tomllib.loads(result)
        self.assertEqual(config["general"]["import"], ["one.toml", "two.toml", "/tmp/custom-config/alacritty/revish.toml"])
        self.assertEqual(config["font"]["size"], 12.5)
        self.assertEqual(config["window"]["opacity"], .9)
        self.assertNotIn("colors", config)
        self.assertEqual(update(result, "/tmp/custom-config/alacritty/revish.toml"), result)

    def test_missing_general_and_legacy_root_import(self):
        result = tomllib.loads(update('import = ["base.toml"]\n[font]\nsize = 14\n', "/tmp/revish.toml"))
        self.assertNotIn("import", result)
        self.assertEqual(result["general"]["import"], ["base.toml", "/tmp/revish.toml"])

    def test_invalid_config_is_rejected(self):
        with self.assertRaises(ValueError):                 # (tomllib's TOMLDecodeError was one)
            update('import = ["oops"', "/tmp/revish.toml")


class FootKittyTests(unittest.TestCase):
    SEEDS = ("#0c0c0c", "#cccccc", "#3b78ff", "#e74856", "#f9f1a5")

    def test_foot_carries_the_whole_palette_in_both_colour_tables(self):
        p = palette(*self.SEEDS)
        text = foot(p)
        for table in ("[colors-dark]", "[colors-light]"):
            self.assertIn(table, text)
        for i in range(8):
            self.assertEqual(text.count(f"regular{i}={p['normal'][i][1:]}"), 2)
            self.assertEqual(text.count(f"bright{i}={p['bright'][i][1:]}"), 2)

    def test_kitty_has_sixteen_colours_and_ui_roles(self):
        p = palette(*self.SEEDS)
        text = kitty(p)
        for i, color in enumerate(p["normal"] + p["bright"]):
            self.assertIn(f"color{i} {color}\n", text)
        for key in ("background", "foreground", "cursor", "selection_background"):
            self.assertRegex(text, rf"(?m)^{key} #")

    def test_include_goes_last_and_never_stacks(self):
        original = "[main]\nfont=mono\n[colors-dark]\nbackground=ffffff\n"
        once = terminal_include.update("foot", original, "/x/revish.ini")
        twice = terminal_include.update("foot", once, "/x/revish.ini")
        self.assertEqual(once, twice)
        self.assertEqual(once.splitlines()[-2:], ["[main]", "include=/x/revish.ini"])
        self.assertIn("background=ffffff", once)
        kit = terminal_include.update("kitty", "font_size 12\ninclude colors.conf\n", "/x/revish.conf")
        self.assertEqual(kit, terminal_include.update("kitty", kit, "/x/revish.conf"))
        self.assertEqual(kit.splitlines(), ["font_size 12", "include colors.conf", "", "include /x/revish.conf"])

    @unittest.skipUnless(shutil.which("foot"), "foot is not installed")
    def test_foot_accepts_the_generated_config(self):
        with tempfile.TemporaryDirectory() as tmp:
            palette_file = Path(tmp) / "revish.ini"
            palette_file.write_text(foot(palette(*self.SEEDS)))
            main = Path(tmp) / "foot.ini"
            main.write_text("[colors-dark]\nbackground=ffffff\n")
            main.write_text(terminal_include.update("foot", main.read_text(), str(palette_file)))
            result = subprocess.run(["foot", "--check-config", "-c", str(main)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
