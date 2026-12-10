"""The picture of the album a sound file belongs to (scripts/cover-art.sh), for players that name no picture: the one
inside the file, else cover.jpg and its kin beside it; nothing for a film or a file that has neither. Folders of the
test's own."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


@unittest.skipUnless(shutil.which("ffmpeg"), "ffmpeg is not installed")
class CoverArt(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.d = Path(self.tmp.name)
        self.env = {"PATH": os.environ["PATH"], "HOME": str(self.d / "home"), "XDG_CACHE_HOME": str(self.d / "cache")}

    def tearDown(self):
        self.tmp.cleanup()

    def sound(self, rel, cover=None):
        f = self.d / rel
        f.parent.mkdir(parents=True, exist_ok=True)
        args = ["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "sine=frequency=300:duration=1"]
        if cover:
            args += ["-f", "lavfi", "-i", f"color=c={cover}:s=200x200", "-frames:v", "1", "-map", "0:a", "-map", "1:v", "-disposition:v", "attached_pic"]
        subprocess.run(args + ["-y", str(f)], check=True)
        return f

    def art(self, f):
        return subprocess.run(["sh", str(ROOT / "scripts/cover-art.sh"), str(f)], env=self.env, capture_output=True, text=True, timeout=60).stdout.strip()

    def test_the_picture_inside_the_file(self):
        from PIL import Image
        f = self.sound("a/inside.mp3", cover="red")
        got = self.art(f)
        self.assertTrue(got.startswith(str(self.d / "cache/revish/covers/")) and got.endswith(".jpg"), got)
        r, g, b = Image.open(got).convert("RGB").getpixel((50, 50))
        self.assertTrue(r > 200 and g < 60 and b < 60, (r, g, b))
        self.assertEqual(self.art(f), got)                                        # made once, found again

    def test_the_picture_beside_the_file(self):
        f = self.sound("b/plain.flac")
        self.assertEqual(self.art(f), "")
        subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "color=c=blue:s=100x100", "-frames:v", "1", "-y", str(f.parent / "cover.jpg")], check=True)
        self.assertEqual(self.art(f), str(f.parent / "cover.jpg"))

    def test_nothing_for_what_is_no_song(self):
        film = self.d / "c/film.mkv"
        film.parent.mkdir(parents=True)
        subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "testsrc2=size=160x90:duration=1", "-y", str(film)], check=True)
        self.assertEqual(self.art(film), "")                                      # a film has frames, not a cover
        self.assertEqual(self.art(self.d / "c/missing.flac"), "")
        self.assertEqual(list((self.d / "cache").rglob("*.jpg")), [])


if __name__ == "__main__":
    unittest.main()
