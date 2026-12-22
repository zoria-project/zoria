"""Your picture is framed, not squeezed (ROADMAP 44): scripts/avatar.sh crop keeps the chosen square as the shell's own
1024 px copy through bin/zoria-imaging, never touches the original, keeps the square inside the picture, and refuses
what is no picture. The file dialog's own chatter is never shown as a message (the user saw a toolkit warning under
their name in CONTROL, 2026-12-10)."""
import hashlib
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "scripts/avatar.sh"


@unittest.skipUnless(shutil.which("ffmpeg") and (ROOT / "bin/zoria-imaging").exists(), "ffmpeg or the picture tool is missing")
class Crop(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        t = Path(self.tmp.name)
        self.env = {"HOME": str(t / "home"), "XDG_STATE_HOME": str(t / "state"), "PATH": os.environ["PATH"], "ZORIA_TEST": "1"}
        self.pic = t / "wide.png"
        subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "color=c=red:s=200x100", "-f", "lavfi", "-i", "color=c=blue:s=200x100",
                        "-filter_complex", "hstack=inputs=2", "-frames:v", "1", "-y", str(self.pic)], check=True)

    def tearDown(self):
        self.tmp.cleanup()

    def run_(self, *args):
        return subprocess.run(["sh", str(SCRIPT), *args], env=self.env, capture_output=True, text=True, timeout=60)

    def colour(self, file, x, y):
        raw = subprocess.run(["ffmpeg", "-v", "quiet", "-i", str(file), "-vf", f"crop=1:1:{x}:{y}", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
                             capture_output=True, check=True).stdout
        return tuple(raw[:3])

    def test_the_size_is_the_pictures_own(self):
        self.assertEqual(self.run_("size", str(self.pic)).stdout.split(), ["400", "100"])

    def test_the_square_is_kept_as_a_copy_and_the_original_stays(self):
        before = hashlib.sha256(self.pic.read_bytes()).hexdigest()
        r = self.run_("crop", str(self.pic), "300", "0", "100")
        self.assertEqual(r.returncode, 0, r.stderr)
        kept = Path(r.stdout.strip())
        self.assertTrue(kept.name.startswith("avatar-") and kept.suffix == ".png" and str(kept).startswith(self.env["XDG_STATE_HOME"]))
        self.assertEqual(subprocess.run([str(ROOT / "bin/zoria-imaging"), "size", str(kept)], capture_output=True, text=True).stdout.split(), ["1024", "1024"])
        r_, g_, b_ = self.colour(kept, 256, 256)
        self.assertTrue(b_ > 200 and r_ < 60, (r_, g_, b_))                        # the right end, where the square was put
        self.assertEqual(hashlib.sha256(self.pic.read_bytes()).hexdigest(), before)
        left = Path(self.run_("crop", str(self.pic), "0", "0", "100").stdout.strip())
        self.assertGreater(self.colour(left, 256, 256)[0], 200)                    # the left end is red
        self.assertEqual(len(list(Path(self.env["XDG_STATE_HOME"], "zoria").glob("avatar-*"))), 1)   # one copy: the older went

    def test_a_square_that_reaches_outside_is_brought_inside(self):
        r = self.run_("crop", str(self.pic), "9999", "-50", "5000")
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertGreater(self.colour(Path(r.stdout.strip()), 256, 256)[2], 200)   # as far right as it goes, a whole 100 px square

    def test_the_lock_screen_gets_the_middle_square_and_loses_it_with_the_picture(self):
        self.env["ZORIA_BASE_CONFIG_HOME"] = str(Path(self.tmp.name) / "conf")
        face = Path(self.env["ZORIA_BASE_CONFIG_HOME"], "zoria/lock-face.png")
        bare = Path(self.tmp.name) / ".face"                       # a name without an ending, as ~/.face and the account's picture
        shutil.copy(self.pic, bare)
        for src in (self.pic, bare):
            r = self.run_("lockface", str(src))
            self.assertEqual((r.returncode, r.stderr), (0, ""))
            self.assertEqual(face.read_bytes()[:8], b"\x89PNG\r\n\x1a\n")
            self.assertEqual(subprocess.run([str(ROOT / "bin/zoria-imaging"), "size", str(face)], capture_output=True, text=True).stdout.split(), ["176", "176"])
            self.assertGreater(self.colour(face, 20, 88)[0], 200)      # the middle of red | blue
            self.assertGreater(self.colour(face, 156, 88)[2], 200)
        self.assertEqual([p.name for p in face.parent.iterdir()], ["lock-face.png"])
        broken = Path(self.tmp.name) / "broken.png"
        broken.write_text("no picture")
        for gone in ("", str(broken), str(Path(self.tmp.name) / "absent.png")):
            self.run_("lockface", str(self.pic))
            self.assertEqual(self.run_("lockface", gone).returncode, 0)
            self.assertFalse(face.exists(), gone)

    def test_what_is_no_picture_is_refused(self):
        notes = Path(self.tmp.name) / "notes.txt"
        notes.write_text("words")
        r = self.run_("crop", str(notes), "0", "0", "10")
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("not a picture", r.stderr)
        fake = Path(self.tmp.name) / "fake.png"
        fake.write_text("words in a file called png")
        self.assertNotEqual(self.run_("crop", str(fake), "0", "0", "10").returncode, 0)
        self.assertFalse(list(Path(self.env["XDG_STATE_HOME"]).rglob("avatar-*")))

    def test_the_dialogs_chatter_is_never_a_message(self):
        script = SCRIPT.read_text()
        for line in script.splitlines():
            if "kdialog --title" in line or "--file-filter=" in line:
                self.assertTrue(line.rstrip().endswith("2>/dev/null"), line)
        qml = (ROOT / "services/Avatar.qml").read_text()
        self.assertIn('root.status = code === 2 ?', qml)                           # only "no dialog to ask with" is said
        self.assertIn("root.offer(f)", qml)                                        # a chosen file goes to the crop, not straight in


if __name__ == "__main__":
    unittest.main()
