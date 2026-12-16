"""Which icon theme the shell uses when none is chosen (ROADMAP 41; the user, 2026-12-09: the icon set is installed and
icons have fallbacks). A theme that is named but not on the computer is passed over; with no full colour set, the sets
ReviSH's installer brings are used (and known to be monochrome, so they are drawn in the surface's ink); a plate icon
named by a whole path gets its mask too."""
import json
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HELPER = ROOT / "bin/revish-helper"


def helper(env, *args):
    return subprocess.run([str(HELPER), *args], env=env, capture_output=True, text=True, timeout=120)


class Default(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        base = Path(self.tmp.name)
        (base / "data/icons").mkdir(parents=True)
        (base / "config/revish").mkdir(parents=True)
        self.base = base
        self.env = {"HOME": str(base / "home"), "XDG_DATA_HOME": str(base / "data"), "XDG_DATA_DIRS": str(base / "none"),
                    "XDG_CONFIG_HOME": str(base / "config"), "REVISH_BASE_CONFIG_HOME": str(base / "config"), "PATH": os.environ["PATH"]}

    def tearDown(self):
        self.tmp.cleanup()

    def theme(self, name, icon=None, inherits=""):
        d = self.base / "data/icons" / name
        (d / "apps").mkdir(parents=True)
        (d / "index.theme").write_text(f"[Icon Theme]\nName={name}\nInherits={inherits}\nDirectories=apps\n\n[apps]\nSize=48\nType=Scalable\n")
        if icon:
            (d / "apps" / f"{icon}.svg").write_text('<svg xmlns="http://www.w3.org/2000/svg" width="48" height="48"/>')

    def map(self, theme=""):
        return json.loads(helper(self.env, "icons", "map", theme).stdout or "{}")

    def test_the_installed_sets_are_the_fallback_and_known_to_be_monochrome(self):
        self.assertEqual(helper(self.env, "icon-themes", "--destination", str(self.base / "data/icons")).returncode, 0)
        m = self.map()
        self.assertGreater(len(m), 5000)
        self.assertIn("Suru++-Asprómauros", m["firefox"])
        self.assertEqual(helper(self.env, "mono-theme", "").stdout.strip(), "true")
        self.assertEqual(helper(self.env, "mono-theme").stdout.strip(), "true")

    def test_a_full_colour_set_comes_first(self):
        helper(self.env, "icon-themes", "--destination", str(self.base / "data/icons"))
        self.theme("Papirus", "firefox")
        self.assertIn("/Papirus/", self.map()["firefox"])
        self.assertEqual(helper(self.env, "mono-theme", "").stdout.strip(), "false")

    def test_a_theme_that_is_named_but_not_here_is_passed_over(self):
        self.theme("Papirus", "firefox")
        (self.base / "config/revish/icon-theme").write_text("Gone-From-This-Computer\n")
        self.assertIn("/Papirus/", self.map()["firefox"])
        (self.base / "config/revish/input.json").write_text(json.dumps({"iconTheme": "Also-Gone"}))
        (self.base / "config/revish/icon-theme").unlink()
        self.assertIn("/Papirus/", self.map()["firefox"])

    def test_a_missing_icon_comes_from_an_inherited_theme(self):
        self.theme("Base", "only-in-base")
        self.theme("Child", "only-in-child", inherits="Base")
        m = self.map("Child")
        self.assertIn("/Child/", m["only-in-child"])
        self.assertIn("/Base/", m["only-in-base"])

    def test_size_aliases_real_hidpi_and_nested_links(self):
        self.theme("Grid", "main")
        folder = self.base / "data/icons/Grid"
        (folder / "apps@2x").symlink_to("apps")
        (folder / "apps/alias.svg").symlink_to("main.svg")
        (folder / "apps/recursive").symlink_to("..")
        (folder / "48x48@2x").mkdir()
        (folder / "48x48@2x/extra.svg").write_text("<svg/>")
        icons = self.map("Grid")
        self.assertEqual(icons["main"], str(folder / "apps/main.svg"))
        self.assertEqual(icons["alias"], str(folder / "apps/alias.svg"))
        self.assertEqual(icons["extra"], str(folder / "48x48@2x/extra.svg"))

    def test_under_a_monochrome_theme_only_its_own_icons_are_tinted(self):
        self.theme("Plain-Mono", "firefox", inherits="Colourful")
        self.theme("Colourful", "gimp")
        m = self.map("Plain-Mono")
        dirs = m[" mono"].split("\n")
        self.assertEqual(dirs, [str(self.base / "data/icons/Plain-Mono") + "/"])       # the colourful parent is not one
        self.assertTrue(m["firefox"].startswith(dirs[0]))
        self.assertFalse(m["gimp"].startswith(dirs[0]))
        self.assertEqual(self.map("Colourful")[" mono"], "")
        icon = (ROOT / "components/AppIcon.qml").read_text()
        self.assertIn("(Config.iconThemeMonochrome && Icons.monoThemed(source))", icon)

    def test_masks_are_used_whenever_icons_are_tinted_and_found_by_a_whole_path(self):
        icon = (ROOT / "components/AppIcon.qml").read_text()
        self.assertIn('readonly property string monoMask: tint && source.indexOf("-symbolic") < 0 ? MonoIcons.mask(source) : ""', icon)
        mono = (ROOT / "services/MonoIcons.qml").read_text()
        self.assertIn('Config.iconStyle === "mono" || Config.iconThemeMonochrome', mono)
        self.assertIn("if (masks[path]) return masks[path]", mono)


if __name__ == "__main__":
    unittest.main()
