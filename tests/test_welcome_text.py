"""The welcome's words (modules/help/welcomeText.js): each fits its place on the grid of 132 by 40 letters, and names only
what is there."""
import json
import re
import shutil
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FILE = ROOT / "modules/help/welcomeText.js"


@unittest.skipUnless(shutil.which("node"), "node reads the words")
class Words(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        js = FILE.read_text().replace(".pragma library", "") + "\nprocess.stdout.write(JSON.stringify({PAGES,HELLO,KEYS,LOOK,WALL,PLACES,SCENES,PARTS,HOW,WHY,MACHINE,HARE}))"
        cls.w = json.loads(subprocess.run(["node", "-e", js], capture_output=True, text=True, check=True).stdout)

    def fits(self, text, room):
        self.assertLessEqual(len(text), room, text)

    def test_every_line_fits_its_place(self):
        w = self.w
        for t in w["PAGES"]:
            self.fits(t, 14)
        for t in [*w["HELLO"]["greeting"].values(), *w["HELLO"]["lines"], *w["HELLO"]["how"]]:
            self.fits(t, 78)
        for _, key, name, what in w["KEYS"]:
            self.fits(key, 14), self.fits(name, 13), self.fits(what, 66)
        for page in ("LOOK", "PARTS", "HOW", "WHY", "MACHINE"):
            self.fits(w[page]["title"], 98), self.fits(w[page]["line"], 98)
        self.fits(w["WALL"]["line"], 86), self.fits(w["WALL"]["living"], 96)
        for name, what in w["PARTS"]["names"].values():
            self.fits(name, 20), self.fits(what, 98)
        for t in w["PARTS"]["small"].values():
            self.fits(t, 32)
        for page, room in (("HOW", 94), ("WHY", 76)):            # the hare stands beside WHY
            self.assertLessEqual(len(w[page]["points"]), 8, page)
            for point in w[page]["points"]:
                self.assertEqual(len(point), 3)
                for t in point:
                    self.fits(t, room)
        self.assertLessEqual(len(w["HARE"]), 10)

    def test_the_parts_are_the_presets_eight(self):
        slots = re.search(r"readonly property var slots: \[(.*?)\n    \]", (ROOT / "services/Settings.qml").read_text(), re.S)[1]
        self.assertEqual(sorted(re.findall(r'id: "(\w+)"', slots)), sorted(self.w["PARTS"]["names"]))

    def test_every_picture_and_scene_has_a_name(self):
        for slug in json.loads((ROOT / "presets/index.json").read_text()):
            v = json.loads((ROOT / f"presets/{slug}.json").read_text())["values"]
            if v.get("config.presetWallpaper"):
                m = re.search(r"-([a-z]+)-quiet\.png$", v["config.presetWallpaper"])
                self.assertIn(m and m[1], self.w["PLACES"], slug)
            if v.get("config.presetScene"):
                self.assertIn(v["config.presetScene"], self.w["SCENES"], slug)

    def test_the_programs_it_names_are_shipped(self):
        said = " ".join(t for p in self.w["HOW"]["points"] for t in p)
        for name in ("INDEX", "WELES", "TRAWL", "LACQUER", "NOX", "STRATA", "SIPHON", "LOCKET", "SCRIM", "SYSADMIN"):
            self.assertIn(name, said)
            self.assertTrue((ROOT / "vendor" / name.lower()).is_dir(), name)


if __name__ == "__main__":
    unittest.main()
