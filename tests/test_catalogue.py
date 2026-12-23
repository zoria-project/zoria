"""scripts/catalogue.sh installs what Settings → Icons and → Colours offer from the community catalogue (ROADMAP 78). The
network is not touched here: the download is a file the test made (ZORIA_CATALOGUE_FILE), the data folder a temporary
one. A good archive lands where themes live; an archive that tries to leave its folder is refused and nothing is
written; a scheme is kept whether it comes as the file or packed; a theme of the same name is replaced whole."""
import io
import os
import subprocess
import tarfile
import tempfile
import unittest
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "scripts/catalogue.sh"


class Catalogue(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)
        self.data = self.dir / "data"
        self.data.mkdir()

    def tearDown(self):
        self.tmp.cleanup()

    def install(self, kind, file, name=None):
        env = dict(os.environ, XDG_DATA_HOME=str(self.data), ZORIA_CATALOGUE_FILE=str(file), TMPDIR=str(self.dir))
        return subprocess.run(["sh", str(SCRIPT), "install", kind, "https://example.invalid/x", name or file.name],
                              env=env, capture_output=True, text=True, timeout=60)

    def tar(self, name, members, mode="w:xz"):
        path = self.dir / name
        with tarfile.open(path, mode) as t:
            for arc, content in members.items():
                info = tarfile.TarInfo(arc)
                body = content.encode()
                info.size = len(body)
                t.addfile(info, io.BytesIO(body))
        return path

    def test_an_icon_theme_is_unpacked_where_themes_live(self):
        r = self.install("icons", self.tar("good.tar.xz", {"Good/index.theme": "[Icon Theme]\nName=Good\n", "Good/16x16/apps/a.svg": "<svg/>"}))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.strip(), "installed\tGood")
        self.assertTrue((self.data / "icons/Good/index.theme").is_file())
        self.assertTrue((self.data / "icons/Good/16x16/apps/a.svg").is_file())

    def test_themes_one_folder_down_are_all_found(self):
        r = self.install("icons", self.tar("pack.tar.xz", {"pack/Light/index.theme": "[Icon Theme]\n", "pack/Dark/index.theme": "[Icon Theme]\n", "pack/README": "x"}))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(sorted(r.stdout.split()), sorted(["installed", "Light", "installed", "Dark"]))
        self.assertFalse((self.data / "icons/pack").exists())                 # only what is a theme is moved in

    def test_a_theme_of_the_same_name_is_replaced_whole(self):
        old = self.data / "icons/Good"
        old.mkdir(parents=True)
        (old / "stale.txt").write_text("old")
        r = self.install("icons", self.tar("good.tar.xz", {"Good/index.theme": "[Icon Theme]\n"}))
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertFalse((old / "stale.txt").exists())
        self.assertEqual([p.name for p in (self.data / "icons").iterdir()], ["Good"])     # nothing left beside it

    def test_an_archive_that_leaves_its_folder_is_refused(self):
        for arc in ("../escape/index.theme", "Good/../../escape/index.theme", "/abs/index.theme"):
            with self.subTest(path=arc):
                path = self.dir / "bad.tar"
                with tarfile.open(path, "w") as t:
                    info = tarfile.TarInfo(arc)
                    info.size = 1
                    t.addfile(info, io.BytesIO(b"x"))
                r = self.install("icons", path)
                self.assertEqual(r.returncode, 1)
                self.assertFalse((self.data / "icons").exists())
                self.assertFalse((self.dir / "escape").exists())
                self.assertFalse(any(self.data.iterdir()))

    def test_a_link_out_of_the_theme_is_dropped_and_one_within_stays(self):
        path = self.dir / "links.tar.xz"
        with tarfile.open(path, "w:xz") as t:
            for arc, content in (("L/index.theme", "[Icon Theme]\nName=L\n"), ("L/16/a.svg", "<svg/>")):
                info = tarfile.TarInfo(arc)
                info.size = len(content)
                t.addfile(info, io.BytesIO(content.encode()))
            for arc, to in (("L/16/b.svg", "a.svg"), ("L/16/far.svg", "../../../../../.ssh/id"), ("L/16/abs.svg", "/etc/passwd")):
                info = tarfile.TarInfo(arc)
                info.type, info.linkname = tarfile.SYMTYPE, to
                t.addfile(info)
        self.install("icons", path)
        self.assertEqual(sorted(p.name for p in (self.data / "icons/L/16").iterdir()), ["a.svg", "b.svg"])

    def test_a_copy_left_by_a_broken_run_is_not_mixed_in(self):
        old = self.data / "icons/Good.replaced-by-catalogue"
        old.mkdir(parents=True)
        (old / "keep").write_text("x")
        for n in (1, 2):
            r = self.install("icons", self.tar("good.tar.xz", {"Good/index.theme": f"[Icon Theme]\nName=Good {n}\n"}))
            self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual((self.data / "icons/Good/index.theme").read_text(), "[Icon Theme]\nName=Good 2\n")
        self.assertEqual([p.name for p in (self.data / "icons/Good").iterdir()], ["index.theme"])
        self.assertEqual(sum(1 for _ in (self.data / "icons").rglob("keep")), 1)

    def test_what_is_not_a_theme_installs_nothing(self):
        r = self.install("icons", self.tar("docs.tar.xz", {"docs/readme.txt": "hello"}))
        self.assertEqual(r.returncode, 1)
        self.assertIn("no icon theme", r.stderr)
        junk = self.dir / "junk.bin"
        junk.write_bytes(b"\x00\x01not an archive")
        r = self.install("icons", junk)
        self.assertEqual(r.returncode, 1)

    def test_a_colour_scheme_as_the_file_itself(self):
        scheme = self.dir / "Sea"
        scheme.write_text("[Colors:Window]\nBackgroundNormal=1,2,3\n")
        r = self.install("colours", scheme)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(r.stdout.strip(), "installed\tSea")
        self.assertTrue((self.data / "color-schemes/Sea.colors").is_file())

    def test_colour_schemes_packed_in_a_zip(self):
        path = self.dir / "schemes.zip"
        with zipfile.ZipFile(path, "w") as z:
            z.writestr("pack/One.colors", "[Colors:Window]\n")
            z.writestr("pack/Two.colors", "[Colors:Window]\n")
            z.writestr("pack/install.sh", "echo no")
        r = self.install("colours", path)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual(sorted(p.name for p in (self.data / "color-schemes").iterdir()), ["One.colors", "Two.colors"])   # the script is not kept

    def test_a_download_address_must_be_https(self):
        env = dict(os.environ, XDG_DATA_HOME=str(self.data), TMPDIR=str(self.dir))
        env.pop("ZORIA_CATALOGUE_FILE", None)
        for url in ("http://example.invalid/x.tar", "file:///etc/passwd", "; rm -rf x"):
            r = subprocess.run(["sh", str(SCRIPT), "install", "icons", url, "x.tar"], env=env, capture_output=True, text=True, timeout=30)
            self.assertEqual(r.returncode, 1, url)
            self.assertIn("not a download address", r.stderr)


if __name__ == "__main__":
    unittest.main()
