"""INDEX launch through the desktop entry, including a non-Plasma KDE theme."""
import os
from pathlib import Path
import tempfile
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]


class IndexStartup(unittest.TestCase):
    def test_launch_and_reopen(self):
        with tempfile.TemporaryDirectory() as home:
            folder = Path(home) / "Próba 1"
            folder.mkdir()
            env = dict(os.environ, HOME=home, XDG_RUNTIME_DIR=home, QT_QPA_PLATFORM="offscreen",
                       QT_QPA_PLATFORMTHEME="kde", XDG_CURRENT_DESKTOP="wayfire",
                       XDG_CONFIG_HOME=home + "/config", XDG_STATE_HOME=home + "/state",
                       XDG_DATA_HOME=home + "/data", XDG_CACHE_HOME=home + "/cache")
            env.pop("KDE_FULL_SESSION", None)
            subprocess.run(["sh", "scripts/build-apps.sh", "--if-stale", "--only", "files"],
                           cwd=ROOT, env=env, check=True)
            shot = Path(home) / "window.png"
            for args in [[folder.as_uri(), "--shot", shot], ["--quit-after", "150"]]:
                subprocess.run(["sh", "scripts/app.sh", "files", *args], cwd=ROOT,
                               env=env, check=True, timeout=10)
            self.assertEqual(shot.read_bytes()[:8], b"\x89PNG\r\n\x1a\n")


if __name__ == "__main__":
    unittest.main()
