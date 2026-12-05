"""The generated Xcursor theme must load through libXcursor itself, not just our own reader."""
import ctypes
import ctypes.util
import os
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
THEMES = {f"revish-{n}": ROOT / f"assets/cursors/revish-{n}" for n in ("sky-glass", "porcelain", "aurora", "neon", "polar", "black-red", "slab-workspace", "progman", "drawers", "mainframe-green", "vga-blue")}


class XcursorImage(ctypes.Structure):
    _fields_ = [("version", ctypes.c_uint32), ("size", ctypes.c_uint32), ("width", ctypes.c_uint32),
                ("height", ctypes.c_uint32), ("xhot", ctypes.c_uint32), ("yhot", ctypes.c_uint32),
                ("delay", ctypes.c_uint32), ("pixels", ctypes.POINTER(ctypes.c_uint32))]


class XcursorImages(ctypes.Structure):
    _fields_ = [("nimage", ctypes.c_int), ("images", ctypes.POINTER(ctypes.POINTER(XcursorImage))), ("name", ctypes.c_char_p)]


@unittest.skipUnless(ctypes.util.find_library("Xcursor"), "libXcursor not installed")
class CursorTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        # libXcursor caches its search path on first use, so one directory serves every test.
        cls.tmp = tempfile.TemporaryDirectory()
        (Path(cls.tmp.name) / "icons").mkdir()
        for name, path in THEMES.items():
            os.symlink(path, Path(cls.tmp.name) / "icons" / name)
        os.environ["XCURSOR_PATH"] = str(Path(cls.tmp.name) / "icons")

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def setUp(self):
        self.lib = ctypes.CDLL(ctypes.util.find_library("Xcursor"))
        self.lib.XcursorLibraryLoadImages.restype = ctypes.POINTER(XcursorImages)
        self.lib.XcursorLibraryLoadImages.argtypes = [ctypes.c_char_p, ctypes.c_char_p, ctypes.c_int]

    def load(self, name, size, theme="revish-sky-glass"):
        imgs = self.lib.XcursorLibraryLoadImages(name.encode(), theme.encode(), size)
        self.assertTrue(bool(imgs), f"{name} did not load")
        return imgs.contents

    def test_arrow_loads_at_each_size_with_a_hotspot(self):
        for size in (24, 32, 48):
            imgs = self.load("left_ptr", size)
            img = imgs.images[0].contents
            self.assertEqual((img.width, img.height), (size, size))
            self.assertLess(img.xhot, size // 2)

    def test_busy_cursor_is_animated(self):
        self.assertGreater(self.load("wait", 32).nimage, 1)

    def test_aliases_resolve(self):
        for alias in ("default", "arrow", "progress", "watch"):
            self.assertGreaterEqual(self.load(alias, 24).nimage, 1)


if __name__ == "__main__":
    unittest.main()
