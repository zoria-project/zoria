"""INDEX asked which screen an app may see (--choose screen; ZORIA's portal asks it when a screen is shared). Offscreen,
with screens said by hand: no real screen is read."""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_files_queue import FILES, ROOT  # noqa: E402


def setUpModule():
    if "ZORIA_FILES_BIN" not in os.environ:
        subprocess.run(["sh", str(ROOT / "build.sh")], check=True, stdout=subprocess.DEVNULL)


class AskScreen(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="index-askscreen-")
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        apps = self.tmp / "data/applications"
        apps.mkdir(parents=True)
        (apps / "fox.desktop").write_text("[Desktop Entry]\nType=Application\nName=Fox\nExec=fox\n")
        self.env = {"PATH": "/usr/bin:/bin", "LANG": "C.UTF-8", "QT_QPA_PLATFORM": "offscreen", "HOME": str(self.tmp / "home"), "XDG_CONFIG_HOME": str(self.tmp / "config"),
                    "XDG_DATA_HOME": str(self.tmp / "data"), "XDG_DATA_DIRS": str(self.tmp / "none"), "XDG_STATE_HOME": str(self.tmp / "state"),
                    "XDG_CACHE_HOME": str(self.tmp / "cache"), "XDG_RUNTIME_DIR": str(self.tmp), "ZORIA_FILES_ROOT": str(self.tmp / "none")}

    def ask(self, steps, *args, screens="eDP-1:1920x1080,HDMI-A-1:2560x1440"):
        r = subprocess.run([str(FILES), "--choose", "screen", "--screens", screens, *args, "--screen-for-test", steps], env=self.env, capture_output=True, text=True, timeout=60)
        self.assertNotIn("Sanitizer", r.stderr)
        return r.returncode, r.stdout.strip()

    def state(self, steps, *args, **more):
        code, out = self.ask(steps, *args, **more)
        self.assertEqual(code, 1)
        return json.loads(out)

    def test_the_screens_by_what_a_person_calls_them(self):
        s = self.state("", "--from", "fox")
        self.assertEqual(s["who"], "Fox wants to see it")
        self.assertEqual(s["rows"], [["eDP-1", "Built-in screen", "1920 \u00d7 1080"], ["HDMI-A-1", "HDMI screen", "2560 \u00d7 1440"]])
        self.assertEqual((s["current"], s["canShare"]), ("eDP-1", True))

    def test_two_connected_the_same_way_are_told_apart(self):
        names = lambda screens: [r[1] for r in self.state("", screens=screens)["rows"]]
        self.assertEqual(names("DP-1:100x100::U27,DP-2:100x100::P24"), ["DisplayPort screen, U27", "DisplayPort screen, P24"])
        self.assertEqual(names("DP-1:100x100::U27,DP-2:100x100::U27"), ["DisplayPort screen, DP-1", "DisplayPort screen, DP-2"])

    def test_the_chosen_one_is_printed(self):
        self.assertEqual(self.ask("share"), (0, "eDP-1"))
        self.assertEqual(self.ask("down,enter"), (0, "HDMI-A-1"))
        self.assertEqual(self.ask("down,down,up,share"), (0, "eDP-1"))

    def test_cancel_and_no_screen_share_nothing(self):
        self.assertEqual(self.state("down,cancel")["current"], "HDMI-A-1")          # refused: no name printed
        self.assertEqual(self.ask("share", screens=""), (1, ""))

    def test_an_enter_that_was_on_its_way_shares_nothing(self):
        self.assertFalse(self.state("hold,enter,share,down,enter")["canShare"])
        self.assertEqual(self.ask("hold,enter,wait:600,enter"), (0, "eDP-1"))

    def test_who_asks_is_plain_text_and_not_endless(self):
        self.assertEqual(self.state("")["who"], "An app wants to see it")
        self.assertEqual(self.state("", "--from-name", "<b>Fox</b>")["who"], "<b>Fox</b> wants to see it")
        self.assertLess(len(self.state("", "--from-name", "x" * 5000)["who"]), 90)


if __name__ == "__main__":
    unittest.main()
