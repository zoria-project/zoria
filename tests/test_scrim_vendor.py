"""SCRIM, the wallpapers, is a project of its own that ZORIA ships (scripts/build-apps.sh builds it from the project beside
this checkout, else from vendor/scrim). The copy carried here is the project's last commit and nothing else, and its look
is read by the same code as the other programs'."""
import json
import os
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / "vendor/scrim"
PROJECT = Path(os.environ.get("SCRIM_SRC") or Path.home() / "Projects/scrim")


class Vendor(unittest.TestCase):
    def test_the_copy_is_whole(self):
        for f in ("build.sh", "src/scrim.cpp", "src/scene.hpp", "src/draw.hpp", "src/sources.hpp", "src/window.hpp", "src/theme.hpp", "tests/test_scrim.py", "tests/window.cpp", "LICENSE", ".revision"):
            self.assertTrue((VENDOR / f).is_file(), f)

    def test_the_copy_is_the_projects_last_commit(self):
        if not (PROJECT / ".git").is_dir():
            self.skipTest("the SCRIM project is not on this machine: the copy is all there is")
        head = subprocess.run(["git", "-C", str(PROJECT), "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
        self.assertEqual((VENDOR / ".revision").read_text().strip(), head, "run scripts/vendor-scrim.sh")
        listed = subprocess.run(["git", "-C", str(PROJECT), "ls-tree", "-r", "--name-only", "HEAD"], capture_output=True, text=True).stdout.split("\n")
        for name in filter(None, listed):
            shown = subprocess.run(["git", "-C", str(PROJECT), "show", "HEAD:" + name], capture_output=True).stdout
            self.assertEqual((VENDOR / name).read_bytes(), shown, name)

    def test_it_reads_the_look_with_the_shells_own_code(self):
        self.assertEqual((VENDOR / "src/theme.hpp").read_text(), (ROOT / "tools/apps/apptheme.hpp").read_text())
        self.assertEqual((VENDOR / "packaging/scrim.svg").read_text(), (ROOT / "assets/app-icons/zoria-scrim.svg").read_text())
        entry = (ROOT / "integrations/applications/zoria-scrim.desktop").read_text()
        self.assertIn("Exec=sh @ROOT@/scripts/app.sh scrim\n", entry)             # ZORIA starts its own build of it
        self.assertIn("StartupWMClass=zoria-scrim", entry)
        self.assertIn('id = "zoria-scrim"', (VENDOR / "src/scrim.cpp").read_text())

    def test_a_presets_scene_is_one_that_is_shipped(self):
        named = {}
        for f in (ROOT / "presets").glob("*.json"):
            d = json.loads(f.read_text())
            if isinstance(d, dict) and d.get("values", {}).get("config.presetScene"):
                named[d["name"]] = d["values"]["config.presetScene"]
        self.assertGreaterEqual(set(named), {"GHOST", "REDLINE"})
        for preset, scene in named.items():
            said = json.loads((VENDOR / "scenes" / scene / "scene.json").read_text())
            self.assertEqual(said["preset"], preset)
            for f in (said["shader"], said["still"], *(l["file"] for l in said.get("layers", []))):
                self.assertTrue((VENDOR / "scenes" / scene / f).is_file(), f"{scene}/{f}")


if __name__ == "__main__":
    unittest.main()
