"""Which icon themes are drawn in one colour (bin/revish-helper mono-theme, tools/helper/system.cpp)."""
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def monochrome(theme, data_home):
    subprocess.run(["sh", str(ROOT / "scripts/build-helper.sh"), "--if-stale"], check=True)
    env = {**os.environ, "XDG_DATA_HOME": str(data_home), "HOME": str(data_home / "home"), "XDG_DATA_DIRS": str(data_home / "none")}
    out = subprocess.run([str(ROOT / "bin/revish-helper"), "mono-theme", theme], capture_output=True, text=True, env=env, check=True)
    return out.stdout.strip() == "true"


class MetadataTests(unittest.TestCase):
    def test_explicit_theme_identity_not_generic_kde_recolor_flag(self):
        with tempfile.TemporaryDirectory() as tmp:
            data = Path(tmp)
            root = data / "icons"
            root.mkdir()
            for theme, name, expected in (("YAMIS-Cosmic", "yet-another-monochrome-icon-set", True),
                                          ("Suru++-Aspromauros", "Suru++ Asprómauros", True),
                                          ("Cawnonical", "Cawnonical Mono-Glyph Icon Suite", True),
                                          ("besgnulinux-mono-black", "Besgnulinux Mono Black", True),
                                          ("breeze", "Breeze", False), ("Papirus", "Papirus", False)):
                folder = root / theme
                folder.mkdir()
                (folder / "index.theme").write_text(f"[Icon Theme]\nName={name}\nFollowsColorScheme=true\n")
                self.assertEqual(monochrome(theme, data), expected, theme)
            (root / "Plain").mkdir()
            (root / "Plain/index.theme").write_text("[Icon Theme]\nName=Plain\nX-ReviSH-Monochrome=true\n")
            self.assertTrue(monochrome("Plain", data))                     # said outright
            self.assertFalse(monochrome("missing", data))
            self.assertFalse(monochrome("../escape", data))


if __name__ == "__main__":
    unittest.main()
