"""Zoom (Ctrl+Plus, Ctrl+Minus, Ctrl+0, Ctrl+wheel): steps of 20 % to 2.2×, then of 25 % up to about 5.4×; the list and
compact views stop growing; thumbnails come from the standard's bigger caches only when shown that big, and the ones
already on screen grow with the zoom. The real window, offscreen, in a home of its own."""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_files_queue import FILES, ROOT  # noqa: E402


def setUpModule():
    if not os.environ.get("INDEX_BUILT"):                           # built already by whoever runs several suites
        subprocess.run(["sh", str(ROOT / "build.sh")], check=True, stdout=subprocess.DEVNULL)


class Zoom(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="index-zoom-"))
        self.here = self.tmp / "home/pictures"
        self.here.mkdir(parents=True)
        for i in range(3):
            Image.new("RGB", (1600, 1200), (40 * i, 120, 200)).save(self.here / f"p{i}.jpg")
        self.env = dict(os.environ, QT_QPA_PLATFORM="offscreen", HOME=str(self.tmp / "home"), XDG_CONFIG_HOME=str(self.tmp / "config"),
                        XDG_CACHE_HOME=str(self.tmp / "cache"), XDG_DATA_HOME=str(self.tmp / "data"), XDG_STATE_HOME=str(self.tmp / "state"),
                        XDG_RUNTIME_DIR=str(self.tmp), ZORIA_FILES_ROOT=str(self.tmp / "none"), ZORIA_FILES_DRIVES="")

    def tearDown(self):
        subprocess.run(["rm", "-rf", str(self.tmp)])

    def run_index(self, *args):
        r = subprocess.run([str(FILES), str(self.here), "--view", "icons", *args], env=self.env, capture_output=True, text=True, timeout=90)
        self.assertEqual(r.returncode, 0, r.stderr)
        return r

    def state(self, *args):
        return json.loads(self.run_index(*args, "--dump-json").stdout)

    def test_the_steps_and_their_ends(self):
        z = self.state()["zoom"]
        self.assertEqual((z["step"], z["grid"]), (0, 64))
        z6 = self.state("--zoom-by", "6")
        self.assertAlmostEqual(z6["zoom"]["factor"], 2.2)
        self.assertEqual(z6["status"], "Icons 220 %")
        top = self.state("--zoom-by", "20")                       # 6 saved, then as far as it goes
        self.assertEqual(top["zoom"]["step"], 10)
        self.assertGreater(top["zoom"]["grid"], 320)
        self.assertGreaterEqual(top["zoom"]["cell"], top["zoom"]["grid"])
        self.assertGreater(top["zoom"]["list"], 100)               # the list zooms too, its icons …
        self.assertEqual(top["status"], "Icons 537 %, the biggest")
        self.assertEqual(json.loads((self.tmp / "config/index/index.json").read_text())["zoom"], 10)
        self.assertGreater(top["zoom"]["text"], self.state("--zoom-by", "0")["zoom"]["text"])   # … and its text
        low = self.state("--zoom-by", "-30")
        self.assertEqual((low["zoom"]["step"], low["status"]), (-2, "Icons 60 %, the smallest"))
        back = self.state("--zoom-by", "0")
        self.assertEqual((back["zoom"]["step"], back["status"]), (0, "Usual size"))

    def test_every_view_zooms_its_icons_and_its_text(self):
        for view in ("list", "compact", "icons"):
            r = subprocess.run([str(FILES), str(self.here), "--view", view, "--zoom-by", "0", "--dump-json"], env=self.env, capture_output=True, text=True, timeout=90)
            usual = json.loads(r.stdout)["zoom"]
            r = subprocess.run([str(FILES), str(self.here), "--view", view, "--zoom-by", "6", "--dump-json"], env=self.env, capture_output=True, text=True, timeout=90)
            big = json.loads(r.stdout)["zoom"]
            key = "list" if view == "list" else "grid"
            self.assertGreater(big[key], usual[key] * 2, view)       # the icons more than double at 2.2×
            text = "names" if view != "list" else "text"
            self.assertGreater(big[text], usual[text], view)          # the text grows as well …
            self.assertLess(big[text], usual[text] * 2.2, view)       # … more gently than the icons

    def test_compact_columns_fit_the_longest_name(self):
        r = subprocess.run([str(FILES), str(self.here), "--view", "compact", "--dump-json"], env=self.env, capture_output=True, text=True, timeout=90)
        usual = json.loads(r.stdout)["zoom"]["cell"]
        (self.here / ("Sewerslvt - " + "A Very Long Name Indeed " * 2 + ".flac")).write_text("x")
        r = subprocess.run([str(FILES), str(self.here), "--view", "compact", "--dump-json"], env=self.env, capture_output=True, text=True, timeout=90)
        self.assertGreater(json.loads(r.stdout)["zoom"]["cell"], usual + 200)   # whole names, not "Sewerslvt - …Indeed .flac"

    def test_ctrl_wheel_steps_a_notch_at_a_time(self):
        self.assertEqual(self.state("--wheel-for-test", "240")["zoom"]["step"], 2)
        self.assertEqual(self.state("--wheel-for-test", "60", "--wheel-for-test", "60")["zoom"]["step"], 3)   # a touchpad adds up
        self.assertEqual(self.state("--wheel-for-test", "-120")["zoom"]["step"], 2)

    def test_big_thumbnails_come_from_the_bigger_caches_and_the_shown_ones_grow(self):
        cache = self.tmp / "cache/thumbnails"
        self.run_index("--shot", str(self.tmp / "usual.png"))
        self.assertTrue(list((cache / "large").glob("*.png")))
        self.assertFalse((cache / "x-large").exists())             # nothing bigger is made until it is shown bigger
        shot = self.tmp / "big.png"
        self.run_index("--zoom-by", "10", "--shot", str(shot))      # zoomed after the small ones were on screen
        made = [Image.open(p) for p in (cache / "x-large").glob("*.png")]
        self.assertEqual(len(made), 3)
        self.assertTrue(all(max(m.size) == 512 for m in made))
        self.assertTrue(all(m.text.get("Thumb::URI", "").startswith("file://") for m in made))
        im = Image.open(shot).convert("RGB")
        widths = []
        for y in range(im.height):                                 # the widest run of the pictures' blue: drawn big, not the small one
            row = [x for x in range(im.width) if (lambda p: p[2] > 150 and p[0] < 90 and p[1] > 100)(im.getpixel((x, y)))]
            if row:
                widths.append(max(row) - min(row))
        self.assertGreater(max(widths), 300)

    def test_the_menu_names_the_keys(self):
        source = (ROOT / "src/index.cpp").read_text()
        self.assertIn('"Bigger\\tCtrl+Plus"', source)
        self.assertIn('"Smaller\\tCtrl+Minus"', source)
        self.assertNotIn("Ctrl++\"", source.split("addAction(\"Bigger")[1].split("\n")[0])


if __name__ == "__main__":
    unittest.main()
