"""revish-imaging mono-icons: in the mono icon styles a plate icon is drawn as its picture, not as a block of ink."""
import importlib.util
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


subprocess.run(["sh", str(ROOT / "scripts/build-imaging.sh"), "--if-stale"], check=True, capture_output=True)


class MonoIcons(unittest.TestCase):
    def test_plates_get_a_mask_and_glyphs_keep_their_silhouette(self):
        from PIL import Image, ImageDraw
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            icons = tmp / "data/icons/hicolor/64x64/apps"
            icons.mkdir(parents=True)
            plate = Image.new("RGBA", (64, 64), (30, 30, 30, 255))                  # a dark square with a white bar inside
            ImageDraw.Draw(plate).rectangle([20, 28, 44, 36], fill=(250, 250, 250, 255))
            plate.save(icons / "plate.png")
            glyph = Image.new("RGBA", (64, 64), (0, 0, 0, 0))                       # a ring on nothing: a glyph already
            ImageDraw.Draw(glyph).ellipse([8, 8, 56, 56], outline=(200, 40, 40, 255), width=6)
            glyph.save(icons / "glyph.png")
            Image.new("RGBA", (64, 64), (90, 120, 200, 255)).save(icons / "flat.png")   # a plate with nothing on it
            apps = tmp / "data/applications"
            apps.mkdir(parents=True)
            for name in ("plate", "glyph", "flat"):
                (apps / f"{name}.desktop").write_text(f"[Desktop Entry]\nType=Application\nName={name}\nExec=true\nIcon={name}\n")
            env = dict(os.environ, XDG_DATA_HOME=str(tmp / "data"), XDG_DATA_DIRS=str(tmp / "none"), XDG_CACHE_HOME=str(tmp / "cache"),
                       XDG_CONFIG_HOME=str(tmp / "config"), QS_ICON_THEME="hicolor")
            out = subprocess.run([str(ROOT / "bin/revish-imaging"), "mono-icons"], env=env, capture_output=True, text=True, timeout=60)
            self.assertEqual(out.returncode, 0, out.stderr)
            index = json.loads(Path(out.stdout.strip()).read_text())
            self.assertIn("plate", index)
            self.assertNotIn("glyph", index)                                          # its own silhouette is the glyph
            self.assertIn("flat", index)                                              # drawn as an outline
            mask = Image.open(index["plate"][len("file://"):]).getchannel("A")
            w, h = mask.size
            self.assertGreater(mask.getpixel((w // 2, h // 2)), 200)                  # the bar: full ink
            self.assertLess(mask.getpixel((w // 6, h // 6)), 80)                      # the plate around it: faint
            flat = Image.open(index["flat"][len("file://"):]).getchannel("A")
            self.assertGreater(flat.getpixel((0, h // 2)), 200)                       # its edge
            self.assertLess(flat.getpixel((w // 2, h // 2)), 80)                      # its middle
            again = subprocess.run([str(ROOT / "bin/revish-imaging"), "mono-icons"], env=env, capture_output=True, text=True, timeout=60)
            self.assertEqual(json.loads(Path(again.stdout.strip()).read_text())["plate"], index["plate"])   # cached, same answer


if __name__ == "__main__":
    unittest.main()
