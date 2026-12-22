"""scripts/labwc-lock.sh starts hyprlock once: a second one (idle lock, then the lock before sleep) would end its PAM
conversation unanswered, which pam_faillock counts as a failed login; three lock the account for ten minutes."""
import os
import shutil
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "scripts/labwc-lock.sh"


class LockOnce(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="zoria-lock-"))
        fake = self.tmp / "fake"
        fake.mkdir()
        self.marker = self.tmp / "started"
        (fake / "hyprlock").write_text(f'#!/bin/sh\necho "$@" > "{self.marker}"\n')      # records that it was started
        (fake / "hyprlock").chmod(0o755)
        self.env = {**os.environ, "PATH": f"{fake}:{os.environ['PATH']}", "XDG_CONFIG_HOME": str(self.tmp), "ZORIA_BASE_CONFIG_HOME": str(self.tmp)}

    def tearDown(self):
        shutil.rmtree(self.tmp, ignore_errors=True)

    def lock(self):
        subprocess.run(["sh", str(SCRIPT)], env=self.env, check=True, timeout=10)

    @unittest.skipIf(subprocess.run(["pgrep", "-u", str(os.getuid()), "-x", "hyprlock"], capture_output=True).returncode == 0,
                     "a real hyprlock runs for this user")
    def test_it_locks_when_nothing_is_locked(self):
        self.lock()
        self.assertTrue(self.marker.exists())
        self.assertIn("-c", self.marker.read_text())

    @unittest.skipIf(subprocess.run(["pgrep", "-u", str(os.getuid()), "-x", "hyprlock"], capture_output=True).returncode == 0,
                     "a real hyprlock runs for this user")
    def test_the_screen_with_the_picture_is_taken_only_while_there_is_a_picture(self):
        conf = self.tmp / "zoria"
        conf.mkdir()
        (conf / "hyprlock.conf").write_text("plain")
        (conf / "hyprlock-face.conf").write_text("faced")
        self.lock()
        self.assertEqual(self.marker.read_text().split()[-1], str(conf / "hyprlock.conf"))
        (conf / "lock-face.png").write_bytes(b"png")
        self.lock()
        self.assertEqual(self.marker.read_text().split()[-1], str(conf / "hyprlock-face.conf"))
        (conf / "hyprlock-face.conf").unlink()                     # a file written before there were two
        self.lock()
        self.assertEqual(self.marker.read_text().split()[-1], str(conf / "hyprlock.conf"))

    def test_it_never_starts_a_second_hyprlock(self):
        sleeper = self.tmp / "running"
        sleeper.mkdir()
        shutil.copy(shutil.which("sleep"), sleeper / "hyprlock")                        # a process named hyprlock
        running = subprocess.Popen([str(sleeper / "hyprlock"), "30"])
        try:
            time.sleep(0.3)
            self.lock()
            self.assertFalse(self.marker.exists())
        finally:
            running.kill()
            running.wait()


if __name__ == "__main__":
    unittest.main()
