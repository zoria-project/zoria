"""One voice and one set of names (the look review, 2026-12-25): "// ", "[ ]" and CAPITALS in the terminal looks alone, a toggle by
the same name everywhere and lit while the thing it names is on, and what is picked with the preset's corners."""
import json
import re
import shutil
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
qml = lambda p: (ROOT / p).read_text()  # noqa: E731


class Words(unittest.TestCase):
    def test_a_title_in_both_voices(self):
        node = shutil.which("node")
        if not node:
            self.skipTest("node is not installed")
        theme = qml("config/Theme.qml")
        acr = re.search(r"readonly property var acronyms: (\[.*?\])", theme, re.S).group(1)
        spelled = re.search(r"readonly property var spelled: \((\{.*?\})\)", theme).group(1)
        body = {f: re.search(r"function %s\(s\) \{(.*?)\n    \}" % f, theme, re.S).group(1) for f in ("say", "head")}
        js = f"const acronyms = {acr}, spelled = {spelled}; let plain = true;\n" + "".join(f"function {f}(s) {{{b}\n}}\n" for f, b in body.items()) + \
            'const t = ["// SYSTEM DASHBOARD", "RUN", "RUN // 5 results", "JOB #12 // exit 1", "NOX // Enter hands it over", "THERMAL  //  hottest 60", "VOL"];' \
            'const a = t.map(head); plain = false; console.log(JSON.stringify([a, t.map(head)]))'
        r = subprocess.run([node, "-e", js], capture_output=True, text=True)
        if r.returncode == 127:
            self.skipTest("node does not start")
        self.assertEqual(r.returncode, 0, r.stderr)
        plain, terminal = json.loads(r.stdout)
        self.assertEqual(plain, ["System dashboard", "Run", "Run  ·  5 results", "Job #12  ·  exit 1", "NOX  ·  Enter hands it over", "Thermal  ·  hottest 60", "Volume"])
        self.assertEqual(terminal, ["// SYSTEM DASHBOARD", "RUN", "RUN // 5 results", "JOB #12 // exit 1", "NOX // Enter hands it over", "THERMAL  //  hottest 60", "VOL"])

    def test_the_terminal_looks_are_ghosts_and_redlines_families(self):
        hud = {p.stem for p in (ROOT / "presets").glob("*.json") if '"config.surfaceStyle": "hud"' in p.read_text()}
        self.assertEqual(hud, {"ghost", "abyssal", "tungsten", "redline", "miasma", "dawnwatch"})


class Toggles(unittest.TestCase):
    def names(self, text, pattern):
        return dict(re.findall(pattern, text))

    def test_one_name_everywhere(self):
        shared = self.names(qml("services/QuickToggles.qml").split("formerTitles")[0], r'id: "(\w+)", title: "([^"]+)"')
        self.assertEqual(shared["mute"], "Sound")
        listed = self.names(qml("services/Settings.qml").split("quickModules")[1].split("]")[0], r'key: "(\w+)", label: "([^"]+)"')
        self.assertEqual(shared, listed)
        for f in ("modules/sidebar/ControlPrefs.qml", "modules/launcher/EverythingMenu.qml"):
            for old in ("Speaker mute", "Microphone mute", "No sleep", '"Mute"'):
                self.assertNotIn(old, qml(f), f)
        self.assertNotIn("Speaker mute", qml("modules/sidebar/LookingGlassControl.qml"))

    def test_lit_means_on(self):
        for f in ("modules/sidebar/Sidebar.qml", "modules/sidebar/LookingGlassControl.qml"):
            self.assertIn('if (key === "mute") return !Audio.muted\n', qml(f), f)
            self.assertIn('if (key === "mic") return Audio.micReady && !Audio.micMuted\n', qml(f), f)

    def test_a_saved_old_name_gives_way_and_yours_stays(self):
        q = qml("services/QuickToggles.qml")
        self.assertIn("title: s.title && s.title !== root.formerTitles[d.id] ? s.title : d.title", q)
        self.assertEqual(json.loads("{" + re.search(r"formerTitles: \(\{(.*?)\}\)", q).group(1) + "}"),
                         {"mute": "Speaker mute", "mic": "Microphone mute", "awake": "No sleep", "remind": "Reminder"})


class Corners(unittest.TestCase):
    def test_square_in_a_square_look_only(self):
        self.assertIn("readonly property real hl: radius > 0 ? Math.min(radius, 12) : 0", qml("config/Theme.qml"))
        for f in ("modules/bar/BarButton.qml", "modules/bar/Clock.qml", "modules/bar/CalendarPopup.qml", "modules/bar/Chip.qml", "modules/bar/ListRow.qml", "modules/launcher/Launcher.qml"):
            self.assertIn("Theme.hl", qml(f), f)


if __name__ == "__main__":
    unittest.main()
