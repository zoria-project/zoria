"""The ZORIA set, wallpapers that programs drew, is a project of its own that ZORIA ships for SCRIM. The copy carried here is
the pictures of the project's last commit and nothing else, and the package takes them along."""
import os
import subprocess
import unittest
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / "vendor/zoria-set"
PROJECT = Path(os.environ.get("ZORIA_SET_SRC") or Path.home() / "Projects/zoria-set")
FOLDERS = ("abstract", "outside", "presets")


class Vendor(unittest.TestCase):
    def test_the_pictures_are_pictures(self):
        found = [p for d in FOLDERS for p in (VENDOR / d).iterdir()]
        self.assertEqual(len(found), 39)
        for p in found:
            with Image.open(p) as i:
                i.load()
                self.assertEqual((i.size, i.format), ((1920, 1080), {".png": "PNG", ".jpg": "JPEG"}[p.suffix]), p.name)

    def test_each_of_the_presets_pictures_has_its_preset(self):
        names = {p.stem for p in (ROOT / "presets").glob("*.json")} | {"cirrus"}      # CIRRUS lives in sky-glass.json
        for p in (VENDOR / "presets").iterdir():
            self.assertIn(p.name.split("-")[0], names)

    def test_the_copy_is_the_projects_last_commit(self):
        if not (PROJECT / ".git").is_dir():
            self.skipTest("the ZORIA set is not on this machine: the copy is all there is")
        git = lambda *a: subprocess.run(["git", "-C", str(PROJECT), *a], capture_output=True).stdout
        self.assertEqual((VENDOR / ".revision").read_text().strip(), git("rev-parse", "HEAD").decode().strip(), "run scripts/vendor-zoria-set.sh")
        listed = git("ls-tree", "-r", "--name-only", "HEAD", "LICENSE", "README.md", *FOLDERS).decode().split()
        self.assertEqual({str(p.relative_to(VENDOR)) for p in VENDOR.rglob("*") if p.is_file()}, {*listed, ".revision"})
        for name in listed:
            self.assertEqual((VENDOR / name).read_bytes(), git("show", "HEAD:" + name), name)

    def test_the_package_takes_them(self):
        pkg = (ROOT / "packaging/arch/PKGBUILD").read_text()
        for d in FOLDERS:
            self.assertIn("vendor/zoria-set/" + d, pkg)


if __name__ == "__main__":
    unittest.main()
