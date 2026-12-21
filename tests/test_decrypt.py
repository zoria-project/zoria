"""Headers that decrypt themselves (PRESETS D41; the user's pick "B, cracking the cipher"): components/TypeText.qml starts
every letter as a scrambled glyph and lands them in a random order, each flashing the accent as it lands; a common prefix
stays put. On in GHOST and its two sub-presets, off everywhere else; a switch and a speed in Settings → Effects."""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
read = lambda p: (ROOT / p).read_text()
GHOSTS = {"GHOST", "ABYSSAL", "TUNGSTEN"}


def presets():
    for p in sorted((ROOT / "presets").glob("*.json")) + sorted((ROOT / "presets/variants").glob("*.json")):
        d = json.loads(p.read_text())
        if isinstance(d, dict):
            yield d


class Decrypt(unittest.TestCase):
    def test_the_component(self):
        t = read("components/TypeText.qml")
        self.assertIn("readonly property bool decrypting: Config.decrypt", t)
        self.assertIn("textFormat: decrypting ? Text.StyledText : Text.PlainText", t)
        self.assertIn("hex(Theme.accent)", t)                                   # the flash as a letter lands
        self.assertIn("hex(Theme.fgFaint)", t)                                  # the scrambled ones, dim
        self.assertIn('c === "&" ? "&amp;" : c === "<" ? "&lt;"', t)            # content is escaped for StyledText
        self.assertRegex(t, r"for \(let i = idx\.length - 1; i > 0; i--\)")    # a random order (Fisher–Yates)
        self.assertIn("for (let i = 0; i < keep; i++) at[i] = 0", t)            # the common prefix stays put
        self.assertIn("Math.ceil(root.order.length / 30)", t)                   # long headers land faster

    def test_settings(self):
        self.assertRegex(read("config/Config.qml"), r"property bool decrypt: false")
        settings = read("services/Settings.qml")
        for key in ("decrypt", "decryptSpeed"):
            self.assertRegex(settings, rf'group: "AMBIENCE", target: "config", key: "{key}"')
        self.assertIn('"decrypt", "decryptSpeed"', read("modules/settings/settingsPages.js"))

    def test_ghost_and_its_two_only(self):
        on = {p["name"] for p in presets() if p["values"].get("config.decrypt") is True}
        self.assertEqual(on, GHOSTS)
        for p in presets():
            if p["name"] in GHOSTS:
                speed = p["values"]["config.decryptSpeed"]
                self.assertLessEqual(30 * speed + 180, 900, p["name"])          # a header is clear in under a second



class LauncherCard(unittest.TestCase):
    """GHOST's launcher names what is selected (PRESETS D54): in GHOST alone, and off by default."""

    def test_in_ghost_alone(self):
        self.assertEqual({p["name"] for p in presets() if p["values"].get("config.launcherScan") is True}, {"GHOST"})
        self.assertRegex(read("config/Config.qml"), r"property bool launcherScan: false")

    def test_a_desktop_already_in_ghost_gets_it_unless_it_said_no(self):
        self.assertIn('if (v["config.presetName"] === "GHOST" && v["config.launcherScan"] === undefined) v["config.launcherScan"] = true',
                      read("services/Settings.qml"))

    def test_the_beam_stands_still_with_reduced_motion(self):
        self.assertIn("if (visible && result && !Config.reducedMotion) pass.start()", read("modules/launcher/IdentCard.qml"))

    def test_the_shader_is_built(self):
        self.assertTrue((ROOT / "modules/launcher/ident-points.frag.qsb").exists())


if __name__ == "__main__":
    unittest.main()
