"""Colours from the wallpaper are the picture's hues with contrast of the shell's own (the user, 2026-12-09: "not one
to one, with contrast"; tools/imaging/imaging.cpp palette). Whatever the picture holds (a mid-grey fog, one flat
colour, a pale beige, neon on black), text can be read on the background, the accent and the warning colours can be
used as text, and red stays red."""
import colorsys
import json
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
IMAGING = ROOT / "bin/revish-imaging"


def rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (1, 3, 5))


def lum(h):
    def lin(v):
        v /= 255
        return v / 12.92 if v <= 0.03928 else ((v + 0.055) / 1.055) ** 2.4
    r, g, b = rgb(h)
    return 0.2126 * lin(r) + 0.7152 * lin(g) + 0.0722 * lin(b)


def contrast(a, b):
    x, y = lum(a), lum(b)
    return (max(x, y) + 0.05) / (min(x, y) + 0.05)


def hue(h):
    r, g, b = (v / 255 for v in rgb(h))
    return colorsys.rgb_to_hls(r, g, b)[0] * 360


class Palette(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        built = subprocess.run(["sh", str(ROOT / "scripts/build-imaging.sh"), "--if-stale"], capture_output=True, text=True)
        if built.returncode != 0 or not IMAGING.exists():
            raise unittest.SkipTest("revish-imaging cannot be built here: " + built.stderr[-200:])
        try:
            from PIL import Image, ImageDraw
        except ImportError:
            raise unittest.SkipTest("Pillow is not installed")
        cls.tmp = tempfile.TemporaryDirectory()
        d = Path(cls.tmp.name)

        def picture(name, base, patches=()):
            im = Image.new("RGB", (320, 200), base)
            draw = ImageDraw.Draw(im)
            for box, colour in patches:
                draw.rectangle(box, fill=colour)
            im.save(d / name)
            return str(d / name)

        cls.pictures = {
            "fog (every colour a mid grey)": picture("fog.png", (128, 130, 134), [((0, 0, 160, 100), (120, 124, 130)), ((200, 120, 320, 200), (140, 138, 132))]),
            "one flat colour": picture("flat.png", (90, 110, 160)),
            "pale beige": picture("beige.png", (236, 226, 208), [((0, 150, 320, 200), (214, 198, 170)), ((250, 20, 300, 60), (196, 150, 120))]),
            "neon on black": picture("neon.png", (4, 4, 8), [((40, 40, 120, 120), (255, 0, 180)), ((200, 60, 300, 160), (0, 255, 200)), ((10, 170, 60, 195), (255, 30, 30))]),
            "dark blue, accent as dark as the ground": picture("navy.png", (10, 18, 60), [((0, 0, 320, 60), (14, 26, 84)), ((240, 120, 300, 180), (40, 30, 110))]),
            "dark wine, a small blue patch": picture("wine.png", (44, 28, 34), [((0, 0, 320, 70), (58, 38, 44)), ((230, 30, 262, 62), (40, 70, 200)), ((240, 90, 300, 190), (236, 236, 240))]),
            "bright red everywhere": picture("red.png", (200, 20, 20), [((0, 0, 320, 80), (230, 60, 40)), ((100, 120, 220, 200), (150, 10, 10))]),
        }

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def palette(self, path):
        out = subprocess.run([str(IMAGING), "palette", path], capture_output=True, text=True, timeout=60)
        self.assertEqual(out.returncode, 0, out.stderr)
        return {k.replace("theme.", ""): v for k, v in json.loads(out.stdout).items()}

    def test_every_role_has_the_contrast_its_job_needs(self):
        for name, path in self.pictures.items():
            with self.subTest(picture=name):
                p = self.palette(path)
                bg = p["bg"]
                self.assertGreaterEqual(contrast(p["fg"], bg), 12, "text")
                self.assertGreaterEqual(contrast(p["fgDim"], bg), 5.4, "dim text")
                self.assertGreaterEqual(contrast(p["fgFaint"], bg), 3.1, "faint text")
                self.assertGreaterEqual(contrast(p["accent"], bg), 4.4, "the accent, used as text")
                self.assertGreaterEqual(contrast(p["onAccent"], p["accent"]), 4.4, "text on the accent")
                self.assertGreaterEqual(contrast(p["critical"], bg), 4.4, "errors")
                self.assertGreaterEqual(contrast(p["amber"], bg), 4.4, "warnings")
                self.assertGreaterEqual(contrast(p["line"], bg), 2.9, "frames")
                self.assertGreater(contrast(p["bgRaised"], bg), contrast(p["bgAlt"], bg))       # two steps of surface one can tell apart
                self.assertGreaterEqual(contrast(p["bgAlt"], bg), 1.08)

    def test_the_background_is_dark_or_light_never_the_middle(self):
        for name, path in self.pictures.items():
            with self.subTest(picture=name):
                bg = self.palette(path)["bg"]
                self.assertTrue(lum(bg) < 0.03 or lum(bg) > 0.78, f"{bg} is in the middle")

    def test_the_hues_are_the_pictures(self):
        beige = self.palette(self.pictures["pale beige"])
        self.assertTrue(20 <= hue(beige["bg"]) <= 60, beige["bg"])                             # a warm paper, not a neutral white
        neon = self.palette(self.pictures["neon on black"])
        self.assertTrue(hue(neon["accent"]) > 280 or 150 < hue(neon["accent"]) < 180, neon["accent"])   # one of its two neons
        navy = self.palette(self.pictures["dark blue, accent as dark as the ground"])
        self.assertTrue(200 <= hue(navy["bg"]) <= 270, navy["bg"])
        self.assertTrue(200 <= hue(navy["accent"]) <= 280, navy["accent"])                     # still blue, only lighter

    def test_the_shell_stands_apart_from_the_picture(self):
        """The user, 2026-12-10: more contrast with the wallpaper than one to one. The accent is the colour that stands
        apart in the picture (a small vivid patch wins over the wall around it), the ground takes that hue, not the
        wall's, and on a dark picture it is a step lighter than the wall; asked for, the shell takes the other side."""
        wine = self.pictures["dark wine, a small blue patch"]
        p = self.palette(wine)
        self.assertTrue(215 <= hue(p["accent"]) <= 245, p["accent"])              # the blue patch, 1 % of the picture
        self.assertTrue(200 <= hue(p["bg"]) <= 250, p["bg"])                      # not the wine of the wall
        self.assertGreater(lum(p["bg"]), lum("#2c1c22"))                          # lighter than the wall it lies on
        self.assertLess(lum(p["bg"]), 0.03)
        out = subprocess.run([str(IMAGING), "palette", wine, "opposite"], capture_output=True, text=True, timeout=60)
        other = {k.replace("theme.", ""): v for k, v in json.loads(out.stdout).items()}
        self.assertGreater(lum(other["bg"]), 0.78)                               # a dark picture, light panels
        self.assertGreaterEqual(contrast(other["fg"], other["bg"]), 12)
        self.assertGreaterEqual(contrast(other["accent"], other["bg"]), 4.4)

    def test_red_is_red_and_amber_is_amber_whatever_the_picture(self):
        for name, path in self.pictures.items():
            with self.subTest(picture=name):
                p = self.palette(path)
                h = hue(p["critical"])
                self.assertTrue(h >= 350 or h <= 14, f"critical {p['critical']} has hue {h:.0f}")
                self.assertTrue(26 <= hue(p["amber"]) <= 50, f"amber {p['amber']} has hue {hue(p['amber']):.0f}")


if __name__ == "__main__":
    unittest.main()
