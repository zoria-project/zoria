"""The interface sounds (services/Sounds.qml, PRESETS D37): the files in assets/sounds are what `revish-assets sounds` draws
(tools/assets/sounds.hpp); a key is the heavy, unhurried clack the user asked for ("slower, with weight"), not a tick; and
the shell knows every sound and plays typing only in its own fields. Nothing here plays a sound."""
import array
import math
import re
import subprocess
import unittest
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOUNDS = ROOT / "assets/sounds"
NAMES = ["key1", "key2", "key3", "key4", "space", "enter", "back", "open", "close", "notify", "alert", "workspace", "shutter",
         "toggle-on", "toggle-off"]


def samples(name):
    with wave.open(str(SOUNDS / f"{name}.wav")) as w:
        fmt = (w.getframerate(), w.getnchannels(), w.getsampwidth())
        return fmt, [v / 32767 for v in array.array("h", w.readframes(w.getnframes()))]


def low_share(x, cutoff=300):
    """The part of the energy a one-pole low-pass at `cutoff` Hz keeps: how much of the sound is the body's thock."""
    a, y, low, total = math.exp(-2 * math.pi * cutoff / 48000), 0.0, 0.0, 0.0
    for v in x:
        y = (1 - a) * v + a * y
        low += y * y
        total += v * v
    return low / total


def ring_ms(x):
    """How long it sounds: until it last rises above 1% of its peak (-40 dB)."""
    peak = max(abs(v) for v in x)
    return max(i for i, v in enumerate(x) if abs(v) > peak * 0.01) / 48


class Files(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        subprocess.run(["sh", str(ROOT / "scripts/build-assets.sh"), "--if-stale"], check=True)

    def test_the_tree_holds_what_the_tool_draws(self):
        r = subprocess.run([str(ROOT / "bin/revish-assets"), "sounds", "--check"], capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(sorted(p.stem for p in SOUNDS.glob("*.wav")), sorted(NAMES))

    def test_short_clean_and_never_clipping(self):
        for name in NAMES:
            fmt, x = samples(name)
            self.assertEqual(fmt, (48000, 1, 2), name)
            self.assertTrue(0.3 <= max(abs(v) for v in x) <= 0.8, name)
            self.assertLess(abs(x[-1]), 0.001, f"{name} ends in silence, not a click")
            self.assertLess(len(x) / 48, 500, f"{name} is short")

    def test_a_key_is_a_heavy_unhurried_clack(self):
        for name in ["key1", "key2", "key3", "key4", "space", "enter"]:
            _, x = samples(name)
            self.assertTrue(100 <= ring_ms(x) <= 220, f"{name} rings {ring_ms(x):.0f} ms: longer than a tick, shorter than a thud")
            self.assertTrue(0.5 <= low_share(x) <= 0.9, f"{name}: {low_share(x):.2f} of it is the body; weight, and a clack on top")
        self.assertGreater(low_share(samples("space")[1]), low_share(samples("key1")[1]), "Space is the heavier key")
        self.assertGreater(ring_ms(samples("enter")[1]), ring_ms(samples("key1")[1]), "and Enter the longest")
        self.assertLess(low_share(samples("back")[1]), low_share(samples("key1")[1]), "Backspace is the lighter one")


class Wiring(unittest.TestCase):
    read = staticmethod(lambda p: (ROOT / p).read_text())

    def test_the_shell_knows_every_sound(self):
        kinds = re.search(r"readonly property var kinds: \(\{(.*?)\}\)", self.read("services/Sounds.qml"), re.S).group(1)
        self.assertEqual(sorted(re.findall(r'"?([a-z0-9-]+)"?:', kinds)), sorted(NAMES))
        bank = re.search(r"readonly property var names: \[(.*?)\]", self.read("services/sound/SoundBank.qml"), re.S).group(1)
        self.assertEqual(sorted(re.findall(r'"([a-z0-9-]+)"', bank)), sorted(NAMES))

    def test_qtmultimedia_stays_optional(self):
        for path in ROOT.rglob("*.qml"):
            if ".work" in path.parts or path.name in ("SoundBank.qml", "QuickLookVideo.qml"):     # the two loaded only on demand
                continue
            self.assertNotIn("import QtMultimedia", path.read_text(), path)
        self.assertIn('Qt.createComponent(Qt.resolvedUrl("sound/SoundBank.qml")', self.read("services/Sounds.qml"))
        self.assertIn("qt6-multimedia: the interface sounds", self.read("packaging/arch/PKGBUILD"))
        look = self.read("modules/quicklook/QuickLookWindow.qml")                  # the quick look's film: by name, when P is pressed
        self.assertIn('source: "QuickLookVideo.qml"', look)
        self.assertIn('active: root.kind === "video" && root.playing', look)
        self.assertNotIn("QuickLookVideo {", look)

    def test_typing_only_in_the_shells_own_windows(self):
        for f in ["modules/launcher/Launcher.qml", "modules/launcher/EverythingMenu.qml", "modules/panels/FloatingPanel.qml",
                  "modules/sidebar/Sidebar.qml", "modules/admin/AdminPanel.qml"]:
            self.assertIn("TypingSounds {}", self.read(f), f)
        watcher = self.read("components/TypingSounds.qml")
        self.assertIn("Window.activeFocusItem", watcher)
        self.assertIn("TextInput.Normal", watcher)                       # a password field makes no sound
        for path in ROOT.rglob("*"):                                     # and nothing reads the keyboard itself
            if path.is_file() and path.suffix in (".qml", ".cpp", ".hpp", ".sh", ".js") and ".work" not in path.parts:
                self.assertNotIn("/dev/input", path.read_text(errors="replace"), path)

    def test_switches_and_events_sound(self):
        self.assertIn("function flip() { Sounds.toggle(!checked); toggled() }", self.read("modules/settings/SettingSwitch.qml"))
        self.assertIn("Sounds.toggle(checked)", self.read("modules/settings/AeroSettingRow.qml"))
        for f in ["modules/sidebar/Sidebar.qml", "modules/sidebar/ControlForm.qml", "modules/sidebar/ControlPrefs.qml", "modules/launcher/EverythingMenu.qml"]:
            self.assertIn("Sounds.toggle(", self.read(f), f)
        self.assertIn("Sounds.notification(n.appName, n.summary)", self.read("services/Notifs.qml"))
        self.assertIn("readonly property var sounds: Sounds", self.read("shell.qml"))     # made at the start, not at its first use
        self.assertIn('"-a", "Screenshot"', self.read("tools/helper/labwc.cpp"))     # the shutter: the screenshot's notice
        self.assertIn("notify-send -a Screenshot", self.read("scripts/screenshot.sh"))

    def test_settings(self):
        settings = self.read("services/Settings.qml")
        config = self.read("config/Config.qml")
        for key in ("sounds", "soundVolume", "soundTyping", "soundPanels", "soundNotify", "soundAlerts", "soundWorkspaces", "soundShutter", "soundToggles"):
            self.assertRegex(settings, rf'group: "UI SOUNDS", target: "config", key: "{key}".*noPreset: true')
            self.assertRegex(config, rf"property (bool|real) {key}:")
        self.assertIn('"UI SOUNDS"', self.read("modules/settings/settingsPages.js"))
        self.assertIn('"UI SOUNDS"', self.read("modules/settings/aeroPages.js"))


if __name__ == "__main__":
    unittest.main()
