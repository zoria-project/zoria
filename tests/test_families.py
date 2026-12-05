"""Six preset families (PRESETS D26, 2026-12-03): STANDARD, PORCELAIN, SKY GLASS, PROGMAN, MAXIMALIST and SLAB WORKSPACE.
Since D33 (2026-12-04) only the six are offered; their former sub-presets (`variantOf`) are no longer listed anywhere, but
their values are kept, whole, in presets/variants, and a session on one keeps its settings. A switch writes the next
shell's settings and reloads at once (no live restyle, no fixed wait)."""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADS = ["STANDARD", "PORCELAIN", "SKY GLASS", "PROGMAN", "GHOST", "SLAB WORKSPACE"]
VARIANTS = {"STANDARD": ["GRAPHITE FLOW", "MIDNIGHT"], "PORCELAIN": ["POLAR LIGHT"], "SKY GLASS": ["AURORA GLASS"],
            "PROGMAN": ["DRAWERS", "VGA BLUE", "MAINFRAME GREEN"], "GHOST": ["NET DIVE", "CHROME CITY", "NEON NOIR", "BLACKOUT", "TERMINAL"],
            "SLAB WORKSPACE": ["BLACK/RED", "RIO"]}


def presets():
    order = json.loads((ROOT / "presets/index.json").read_text())
    return [json.loads((ROOT / f"presets/{i}.json").read_text()) for i in order]


def variants():
    return [json.loads(p.read_text()) for p in sorted((ROOT / "presets/variants").glob("*.json"))]


class Families(unittest.TestCase):
    def test_only_the_six_heads_are_offered(self):
        self.assertEqual([p["name"] for p in presets()], HEADS)
        for p in presets():
            self.assertNotIn("variantOf", p)
            self.assertTrue(p.get("group"), p["name"])                      # Modern, Light, Glass, Retro, Cyberpunk, Workstation
        index = json.loads((ROOT / "presets/index.json").read_text())
        self.assertEqual(sorted(index), sorted(p.stem for p in (ROOT / "presets").glob("*.json") if p.stem != "index"))

    def test_the_former_sub_presets_keep_their_values(self):
        got = {}
        for p in variants():
            self.assertIn(p["variantOf"], HEADS, p["name"])
            self.assertTrue(p["values"], p["name"])
            got.setdefault(p["variantOf"], []).append(p["name"])
        self.assertEqual({k: sorted(v) for k, v in got.items()}, {k: sorted(v) for k, v in VARIANTS.items()})

    def test_a_session_on_one_keeps_its_settings(self):
        s = (ROOT / "services/Settings.qml").read_text()
        folded = s.split("readonly property var foldedPresets: ({")[1].split("})")[0]
        for head, names in VARIANTS.items():
            for name in names:
                self.assertIn(f'"{name}": "{head}"', folded)
        body = s.split("function inferPreset() {")[1].split("\n    }")[0]
        self.assertIn("foldedPresets[former]", body)
        self.assertIn("set(named, renamed)", body)                          # the name changes, nothing is applied

    def test_gallery_shows_families(self):
        gallery = (ROOT / "modules/settings/PresetGallery.qml").read_text()
        self.assertIn("model: Settings.families", gallery)
        self.assertNotIn("model: Settings.presets", gallery)
        settings = (ROOT / "services/Settings.qml").read_text()
        self.assertIn("readonly property var families: builtinPresets.filter(p => !p.variantOf)", settings)


class Ghost(unittest.TestCase):
    """GHOST, formerly MAXIMALIST (D34): the vector deck."""
    def test_polished_but_still_the_hud(self):
        v = json.loads((ROOT / "presets/ghost.json").read_text())["values"]
        self.assertEqual((v["config.surfaceStyle"], v["config.launcherStyle"], v["config.meterStyle"]), ("hud", "palette", "nerd"))
        self.assertEqual((v["config.barLabelStyle"], v["theme.font"]), ("nerd", "Iosevka Nerd Font"))   # Nerd glyphs by default (the user's call)
        self.assertIs(v["config.crtEffects"], True)
        self.assertEqual((v["theme.accent"], v["theme.bracketInk"], v["theme.critical"]), ("#f0f0f0", "#ffffff", "#ff3b3b"))   # D27: monochrome, red only for critical
        for key in ("theme.bg", "theme.fg", "theme.line", "theme.lineDim", "theme.fgDim", "theme.fgFaint"):
            c = v[key].lstrip("#")
            self.assertTrue(c[0:2] == c[2:4] == c[4:6], key + " is a grey")
        self.assertEqual(v["theme.fontDisplay"], "Fira Sans Condensed")     # packaged (ttf-fira-sans), not a font in ~/.fonts
        self.assertIn("ttf-fira-sans", (ROOT / "packaging/arch/PKGBUILD").read_text())
        # the old monochrome look is still a colour pack
        self.assertIn('name: "MONOCHROME"', (ROOT / "services/Themes.qml").read_text())


class RetrofutureVariants(unittest.TestCase):
    """NET DIVE (a dive into the net: teal black, aqua phosphor, amber corners) and CHROME CITY (a neon street: signal
    yellow, hot red frames, cyan for what is live, a glitch on arrival): the MAXIMALIST deck in two moods, under names of
    their own (no product named anywhere)."""

    def values(self, name):
        path = ROOT / f"presets/{name}.json"
        return json.loads((path if path.exists() else ROOT / f"presets/variants/{name}.json").read_text())

    def test_two_moods_of_the_same_deck(self):
        head = self.values("ghost")["values"]
        for name in ("net-dive", "chrome-city"):
            p = self.values(name)
            self.assertEqual(p["variantOf"], "GHOST")
            v = p["values"]
            for key in ("config.surfaceStyle", "config.barStyle", "config.launcherStyle", "config.controlStyle", "config.crtEffects"):
                self.assertEqual(v[key], head[key], name + " " + key)            # the same deck
            self.assertGreater(v["config.glow"], 0)                             # glow on the HUD (Box: hud as well as glass)
            self.assertNotEqual(v["theme.bracketInk"], head["theme.bracketInk"])
        self.assertEqual(self.values("net-dive")["values"]["theme.accent"], "#3cffd0")
        chrome = self.values("chrome-city")["values"]
        self.assertEqual((chrome["theme.accent"], chrome["theme.line"]), ("#f5e600", "#ff3e4d"))
        self.assertIs(chrome["config.glitch"], True)

    def test_the_adapters_know_them(self):
        import sys
        sys.path.insert(0, str(ROOT / "tests/shim"))
        sys.path.insert(0, str(ROOT / "tests/shim"))
        import lock
        import tokens
        for name in ("NET DIVE", "CHROME CITY"):
            self.assertTrue(tokens.tokens(name)["border.active"])
            self.assertIn(name.lower().replace(" ", "-"), tokens.SCHEMES)
            self.assertTrue(lock.render(name))

    def test_glow_reaches_the_hud(self):
        self.assertIn('(Config.surfaceStyle === "glass" || Config.surfaceStyle === "hud")', (ROOT / "components/Box.qml").read_text())
        self.assertIn("Theme.bracketInk.a > 0 ? Theme.bracketInk : Theme.fg", (ROOT / "components/Brackets.qml").read_text())


class FastSwitch(unittest.TestCase):
    def test_a_switch_writes_and_reloads_at_once(self):
        s = (ROOT / "services/Settings.qml").read_text()
        body = re.search(r"function applyPreset\(preset\) \{(.*?)\n    \}", s, re.S).group(1)
        self.assertIn("switchTo(", body)
        self.assertNotIn("applyPresetValues", body)                          # no live restyle first
        self.assertIn("Timer { id: presetReload; interval: 30;", s)
        self.assertIn("pushAfterReload: pushAfterReload", s)                 # the new shell pushes the look out
        self.assertIn("if (o.pushAfterReload === true)", s)
        switch = re.search(r"function switchTo\(presetValues, status\) \{(.*?)\n    \}", s, re.S).group(1)
        self.assertIn("item.noPreset && values.hasOwnProperty(id(item))", switch)   # your picture and the like stay
        self.assertIn('key !== "config.presetName"', switch)


if __name__ == "__main__":
    unittest.main()
