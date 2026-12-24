"""WPenguins is a project of its own that ZORIA ships (scripts/build-apps.sh builds it from the project beside this
checkout, else from vendor/wpenguins). The copy carried here is the project's last commit and nothing else, and it knows
the presets that services/Penguins.qml names."""
import os
import re
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / "vendor/wpenguins"
PROJECT = Path(os.environ.get("WPENGUINS_SRC") or Path.home() / "Projects/wpenguins")


class Vendor(unittest.TestCase):
    def test_the_copy_is_whole(self):
        for f in ("build.sh", "src/wpenguins.cpp", "src/art.hpp", "src/flock.hpp", "src/sky.hpp", "src/sprite.hpp", "src/windows.hpp", "tests/flock.cpp", "LICENSE", ".revision"):
            self.assertTrue((VENDOR / f).is_file(), f)

    def test_the_copy_is_the_projects_last_commit(self):
        if not (PROJECT / ".git").is_dir():
            self.skipTest("the WPenguins project is not on this machine: the copy is all there is")
        head = subprocess.run(["git", "-C", str(PROJECT), "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
        self.assertEqual((VENDOR / ".revision").read_text().strip(), head, "run scripts/vendor-wpenguins.sh")
        listed = subprocess.run(["git", "-C", str(PROJECT), "ls-tree", "-r", "--name-only", "HEAD"], capture_output=True, text=True).stdout.split("\n")
        for name in filter(None, listed):
            shown = subprocess.run(["git", "-C", str(PROJECT), "show", "HEAD:" + name], capture_output=True).stdout
            self.assertEqual((VENDOR / name).read_bytes(), shown, name)

    def test_it_has_the_colours_of_the_presets_named_here(self):
        named = re.search(r"readonly property var own: \[(.*?)\]", (ROOT / "services/Penguins.qml").read_text()).group(1)
        known = re.search(r"QStringList n\{(.*?)\}", (VENDOR / "src/sprite.hpp").read_text()).group(1)
        for preset in re.findall(r'"(\w+)"', named):
            self.assertIn(f'"{preset.lower()}"', known)


if __name__ == "__main__":
    unittest.main()
