"""The tonal language and STANDARD (2026-12-03): soft controls instead of inverted ones, tiles, rings and a greeting in
CONTROL, the bar's groups on islands, workspace pills, glyphs that carry the state; your picture (scripts/avatar.sh,
services/Avatar.qml); and the presets that do not ask for any of it keep their look (every new branch is gated)."""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests/shim"))
import presets as P  # noqa: E402

SETTINGS = (ROOT / "services/Settings.qml").read_text()


def qml(path):
    return (ROOT / path).read_text()


class Standard(unittest.TestCase):
    def test_standard_speaks_the_tonal_language(self):
        v = P.bundle("STANDARD")
        self.assertIs(v["config.tonal"], True)
        self.assertEqual(v["config.controlStyle"], "cards")
        self.assertEqual(v["config.barLabelStyle"], "icons")
        self.assertIs(v["config.barIslands"], True)
        self.assertIs(v["config.workspacePills"], True)
        self.assertGreater(v["config.barMargin"], 0)                  # it floats
        self.assertEqual(v["config.barPosition"], "bottom")           # still the ordinary desktop: the panel at the bottom
        self.assertIn("media", v["config.barModules"])

    def test_no_other_preset_turns_it_on(self):
        family = {}
        for f in (ROOT / "presets").glob("*.json"):
            d = json.loads(f.read_text())
            if isinstance(d, dict):
                family[d["name"]] = d.get("variantOf", d["name"])
        for name in P.names() if hasattr(P, "names") else []:
            if family.get(name) in ("STANDARD", "VESPER"):                 # STANDARD's own and VESPER, STANDARD toned down
                continue
            v = P.bundle(name)
            self.assertFalse(v.get("config.tonal", False), name)

    def test_the_knobs_are_registered(self):
        self.assertRegex(SETTINGS, r'key: "tonal", type: "bool"')
        self.assertRegex(SETTINGS, r'key: "barIslands", type: "bool"')
        self.assertRegex(SETTINGS, r'key: "workspacePills", type: "bool"')
        self.assertIn('options: ["hud", "compact", "classic", "dashboard", "cards", "looking-glass"]', SETTINGS)
        self.assertIn('options: ["text", "nerd", "icons"]', SETTINGS)
        self.assertIn('"config.tonal"', SETTINGS)                    # in the frame slot

    def test_accent_ink_is_readable(self):
        v = P.bundle("STANDARD")

        def lum(c):
            c = c.lstrip("#")[-6:]
            ch = [int(c[i:i + 2], 16) / 255 for i in (0, 2, 4)]
            ch = [x / 12.92 if x <= 0.03928 else ((x + 0.055) / 1.055) ** 2.4 for x in ch]
            return 0.2126 * ch[0] + 0.7152 * ch[1] + 0.0722 * ch[2]

        def ratio(a, b):
            la, lb = sorted((lum(a), lum(b)), reverse=True)
            return (la + 0.05) / (lb + 0.05)
        self.assertGreaterEqual(ratio(v["theme.accent"], v["theme.onAccent"]), 7)     # the current workspace, filled discs
        self.assertGreaterEqual(ratio(v["theme.accent"], v["theme.surface"]), 4.5)    # accent text on the panel
        self.assertGreaterEqual(ratio(v["theme.fgDim"], v["theme.surface"]), 4.5)     # the words under each tile


class Gated(unittest.TestCase):
    """Each tonal branch sits behind its knob, so the other presets render as before (their screenshots hold)."""

    def test_branches_are_gated(self):
        self.assertIn("readonly property bool tonal: Theme.tonal && !bevel && !aero", qml("components/Btn.qml"))
        self.assertIn("readonly property bool tonal: Theme.tonal", qml("modules/bar/Chip.qml"))
        bar = qml("modules/bar/Bar.qml")
        self.assertIn("readonly property bool soft: Theme.tonal && Config.barInset > 0", bar)
        self.assertIn("Island {", bar)
        island = qml("modules/bar/Island.qml")
        self.assertIn("readonly property int pad: on ? 5 : 0", island)                # no islands: the same row as before
        self.assertIn("columnSpacing: 2", island)                                   # a grid since the side bar (ROADMAP 7.2)
        self.assertIn("rowSpacing: 2", island)
        self.assertIn("readonly property int barInset: barIntegrated && !tonal ? 0 : barMargin", qml("config/Config.qml"))
        side = qml("modules/sidebar/Sidebar.qml")
        self.assertIn('readonly property bool cardsStyle: panelStyle === "cards"', side)
        self.assertIn("visible: ControlLayout.shown(\"quick\") && !root.cardsStyle", side)

    def test_the_terminal_voice_is_ghosts_and_redlines_alone(self):
        theme = qml("config/Theme.qml")
        self.assertIn('readonly property bool plain: tonal || Config.surfaceStyle !== "hud"', theme)
        self.assertIn('function tag(s) { return plain ? String(s) : "[ " + String(s).toUpperCase() + " ]" }', theme)
        self.assertIn('"// SYSTEM DASHBOARD"', qml("modules/sidebar/Sidebar.qml"))


class SentenceCase(unittest.TestCase):
    """Theme.say: a SHOUTED LABEL in sentence case, acronyms kept; mixed case and glyphs untouched."""

    def test_say(self):
        theme = qml("config/Theme.qml")
        acr = re.search(r"readonly property var acronyms: (\[.*?\])", theme, re.S).group(1)
        spelled = re.search(r"readonly property var spelled: \((\{.*?\})\)", theme).group(1)
        body = re.search(r"function say\(s\) \{(.*?)\n    \}", theme, re.S).group(1)
        js = f"const plain = true, acronyms = {acr}, spelled = {spelled};\nfunction say(s) {{{body}\n}}\n" + \
            'console.log(JSON.stringify(["SHUT DOWN", "CPU LOAD", "Wi-Fi", "WI-FI", "CONFIRM?", "OK", "LOG OUT", "\\u{F0425}", "ALL APPLICATIONS"].map(say)))'
        node = shutil.which("node")
        if not node:
            self.skipTest("node is not installed")
        r = subprocess.run([node, "-e", js], capture_output=True, text=True)
        if r.returncode == 127:
            self.skipTest("node does not start")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(json.loads(r.stdout), ["Shut down", "CPU load", "Wi-Fi", "Wi-Fi", "Confirm?", "OK", "Log out", "\U000F0425", "All applications"])


class PresetsKeepWhatTheyDoNotOwn(unittest.TestCase):
    def test_reset_keeps_no_preset_values_in_the_file(self):
        body = re.search(r"function resetAll\(\) \{(.*?)\n    \}", SETTINGS, re.S).group(1)
        self.assertIn("item.noPreset && values.hasOwnProperty(id(item))", body)
        self.assertRegex(SETTINGS, r'key: "avatar", type: "string".*noPreset: true')


class AvatarScript(unittest.TestCase):
    TOOL = ROOT / "scripts/avatar.sh"

    def run_tool(self, *args, env):
        return subprocess.run(["sh", str(self.TOOL), *args], env=env, capture_output=True, text=True, timeout=20)

    def test_find_and_keep(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            home, state = tmp / "home", tmp / "state"
            home.mkdir()
            env = dict(os.environ, HOME=str(home), XDG_STATE_HOME=str(state), USER="nobody-zoria-test")
            env.pop("ZORIA_TEST", None)
            self.assertEqual(self.run_tool("find", "", env=env).stdout.strip(), "")          # nothing: the initial stands in
            (home / ".face").write_bytes(b"\x89PNG\r\n\x1a\n")
            self.assertEqual(self.run_tool("find", "", env=env).stdout.strip(), str(home / ".face"))
            pic = tmp / "Me.JPG"
            pic.write_bytes(b"\xff\xd8\xff")
            self.assertEqual(self.run_tool("find", str(pic), env=env).stdout.strip(), str(pic))   # your choice first
            first = self.run_tool("keep", str(pic), env=env).stdout.strip()
            self.assertTrue(first.startswith(str(state / "zoria" / "avatar-")) and first.endswith(".jpg"), first)
            self.assertTrue(Path(first).is_file())
            bad = self.run_tool("keep", str(tmp / "notes.txt"), env=env)
            self.assertNotEqual(bad.returncode, 0)
            self.assertEqual(sorted(p.name for p in (state / "zoria").iterdir()), [Path(first).name])
            self.assertFalse((home / ".face").read_bytes() != b"\x89PNG\r\n\x1a\n")                # ~/.face is never written
            # a test session looks only at what it was given: the machine's pictures would make its screenshots differ
            self.assertEqual(self.run_tool("find", "", env=dict(env, ZORIA_TEST="1")).stdout.strip(), "")


if __name__ == "__main__":
    unittest.main()
