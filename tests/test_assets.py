"""ReviSH's own pictures (assets/): bin/revish-assets (tools/assets, scripts/build-assets.sh) draws every wallpaper,
cursor theme and pixel icon exactly as they are in the tree. `--check` draws in memory and compares, writing nothing."""
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "bin/revish-assets"
PLAIN = ["porcelain", "aurora", "neon", "polar", "black-red", "slab-workspace", "progman", "drawers", "mainframe-green", "vga-blue"]


class Assets(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        built = subprocess.run(["sh", str(ROOT / "scripts/build-assets.sh"), "--if-stale"], capture_output=True, text=True)
        if built.returncode != 0 or not TOOL.exists():
            raise unittest.SkipTest("revish-assets cannot be built here: " + built.stderr[-200:])

    def check(self, *args):
        r = subprocess.run([str(TOOL), "--check", *args], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertIn("all equal", r.stdout)

    def test_the_wallpapers_are_what_the_tool_draws(self):
        self.check("wallpapers")

    def test_a_picture_drawn_alone_comes_out_the_same(self):
        # the grain's noise no longer depends on which other pictures are drawn in the same run
        with tempfile.TemporaryDirectory() as tmp:
            for name in ("magnesium-slab.png", "liquid-sky.png"):
                shutil.copy(ROOT / "assets/wallpapers" / name, tmp)
            self.check("wallpapers", tmp, "liquid-sky.png")
            self.check("wallpapers", tmp, "magnesium-slab.png")

    def test_every_cursor_theme(self):
        self.check("cursor")
        for name in PLAIN:
            self.check("cursor", name)

    def test_the_pixel_icons(self):
        self.check("pixel-icons")

    def test_check_notices_a_changed_picture(self):
        with tempfile.TemporaryDirectory() as tmp:
            for f in (ROOT / "assets/pixel-icons").glob("*.png"):
                shutil.copy(f, tmp)
            shutil.copy(ROOT / "assets/pixel-icons/folder.png", Path(tmp) / "trash.png")
            r = subprocess.run([str(TOOL), "--check", "pixel-icons", tmp], capture_output=True, text=True)
            self.assertEqual(r.returncode, 1)
            self.assertIn("DIFF " + str(Path(tmp) / "trash.png"), r.stdout)
            self.assertEqual(r.stdout.count("DIFF "), 1)


if __name__ == "__main__":
    unittest.main()
