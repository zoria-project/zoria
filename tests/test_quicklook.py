"""The quick look's probe (ROADMAP 29; scripts/quicklook.sh --probe): what each kind of file is said to be and what is
made for its preview, in a cache of the test's own. Nothing is written beside the files."""
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "scripts/quicklook.sh"
PDF = (b"%PDF-1.4\n1 0 obj<</Type/Catalog/Pages 2 0 R>>endobj\n2 0 obj<</Type/Pages/Kids[3 0 R 4 0 R]/Count 2>>endobj\n"
       b"3 0 obj<</Type/Page/Parent 2 0 R/MediaBox[0 0 200 200]>>endobj\n4 0 obj<</Type/Page/Parent 2 0 R/MediaBox[0 0 200 200]>>endobj\n"
       b"trailer<</Root 1 0 R>>\n%%EOF\n")


class Probe(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name) / "files"
        self.dir.mkdir()
        self.cache = Path(self.tmp.name) / "cache"
        self.env = dict(os.environ, XDG_CACHE_HOME=str(self.cache))

    def tearDown(self):
        self.tmp.cleanup()

    def probe(self, path, page=None):
        r = subprocess.run(["sh", str(SCRIPT), "--probe", str(path)] + ([str(page)] if page else []), env=self.env, capture_output=True, text=True, timeout=60)
        return json.loads(r.stdout)

    def test_text_comes_whole_and_survives_awkward_characters(self):
        f = self.dir / "notes.md"
        f.write_text('# title\n\tindented "quoted" back\\slash\nzażółć\x1b[31m\n')
        d = self.probe(f)
        self.assertEqual((d["kind"], d["name"], d["size"]), ("text", "notes.md", f.stat().st_size))
        self.assertEqual(d["text"], '# title\n\tindented "quoted" back\\slash\nzażółć[31m')        # the escape character is dropped, nothing else
        self.assertEqual(self.probe(self.dir / "empty.txt" if (self.dir / "empty.txt").write_text("") is not None else f)["kind"], "text")

    def test_a_pipe_is_named_and_never_read(self):
        """reading a pipe no one writes to waits for ever: the preview would hang"""
        os.mkfifo(self.dir / "pipe")
        r = subprocess.run(["sh", str(SCRIPT), "--probe", str(self.dir / "pipe")], env=self.env, capture_output=True, text=True, timeout=20)
        self.assertEqual((json.loads(r.stdout)["kind"], json.loads(r.stdout)["name"]), ("other", "pipe"))

    def test_a_length_nobody_knows_is_nought(self):
        """ffprobe says N/A for some films: that is no number, and the whole answer would be no JSON"""
        tools = self.dir / "bin"
        tools.mkdir()
        for name, says in (("ffprobe", "N/A"), ("file", "video/mp4")):
            (tools / name).write_text(f"#!/bin/sh\necho {says}\n")
            (tools / name).chmod(0o755)
        self.env["PATH"] = f"{tools}:{os.environ['PATH']}"
        f = self.dir / "film.mp4"
        f.write_bytes(b"not a film")
        self.assertEqual((self.probe(f)["kind"], self.probe(f)["duration"]), ("video", 0))

    def test_a_picture_is_shown_as_it_is(self):
        from PIL import Image
        f = self.dir / "pic.png"
        Image.new("RGB", (40, 30), "red").save(f)
        d = self.probe(f)
        self.assertEqual((d["kind"], d["mime"], d["preview"]), ("image", "image/png", str(f)))
        self.assertFalse(self.cache.exists())                                       # nothing had to be made for it

    @unittest.skipUnless(shutil.which("pdftoppm") and shutil.which("pdfinfo"), "poppler's tools are not installed")
    def test_a_pdfs_page_is_rendered_into_the_cache_once(self):
        f = self.dir / "paper.pdf"
        f.write_bytes(PDF)
        d = self.probe(f)
        self.assertEqual((d["kind"], d["pages"], d["page"]), ("pdf", 2, 1))
        first = Path(d["preview"])
        self.assertTrue(first.is_file() and first.parent == self.cache / "zoria/quicklook")
        stamp = first.stat().st_mtime_ns
        self.assertEqual(self.probe(f)["preview"], str(first))
        self.assertEqual(first.stat().st_mtime_ns, stamp)                           # the same page: not rendered again
        second = self.probe(f, 2)
        self.assertEqual(second["page"], 2)
        self.assertNotEqual(second["preview"], str(first))
        self.assertEqual(self.probe(f, 9)["page"], 2)                               # past the end: the last page
        self.assertEqual(sorted(p.name for p in self.dir.iterdir()), ["paper.pdf"])  # nothing beside the file

    @unittest.skipUnless(shutil.which("ffmpeg") and shutil.which("ffprobe"), "ffmpeg is not installed")
    def test_a_film_gets_a_frame_and_its_length(self):
        f = self.dir / "clip.mp4"
        made = subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "testsrc=duration=2:size=160x120:rate=10", "-pix_fmt", "yuv420p", str(f)], capture_output=True)
        if made.returncode != 0 or not f.exists():
            self.skipTest("this ffmpeg cannot make the test clip")
        d = self.probe(f)
        self.assertEqual((d["kind"], d["duration"]), ("video", 2))
        self.assertTrue(Path(d["preview"]).is_file() and Path(d["preview"]).stat().st_size > 0)

    def test_a_folder_lists_what_is_in_it_and_the_rest_says_what_it_is(self):
        (self.dir / "sub").mkdir()
        (self.dir / "a.txt").write_text("x")
        d = self.probe(self.dir)
        self.assertEqual((d["kind"], d["size"], d["text"].split("\n")), ("folder", 2, ["sub/", "a.txt"]))
        blob = self.dir / "blob.bin"
        blob.write_bytes(b"\x00\x01\x02\xff" * 2000)
        d = self.probe(blob)
        self.assertEqual((d["kind"], d["text"], d["preview"]), ("other", "", ""))
        self.assertEqual(self.probe(self.dir / "gone.txt")["kind"], "missing")


if __name__ == "__main__":
    unittest.main()
