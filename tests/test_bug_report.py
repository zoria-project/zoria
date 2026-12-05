"""scripts/bug-report.sh (Meta+Shift+B, the launcher's "bug"): one folder with what a report needs, nothing sent anywhere.
Run here without a compositor and cut off from your desktop: a scratch HOME, no display, no session bus, and the test qs
(tests/bin/qs) that refuses to reach a running shell."""
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class BugReport(unittest.TestCase):
    def test_the_folder_has_the_note_the_versions_and_the_selfcheck(self):
        with tempfile.TemporaryDirectory() as tmp:
            env = {k: v for k, v in os.environ.items()
                   if k not in ("WAYLAND_DISPLAY", "DISPLAY", "DBUS_SESSION_BUS_ADDRESS", "HYPRLAND_INSTANCE_SIGNATURE",
                                "WAYFIRE_SOCKET", "REVISH_COMPOSITOR", "REVISH_TEST_QS_PID", "REVISH_TEST_QS_PIDFILE")}
            env.update(HOME=tmp, XDG_CONFIG_HOME=f"{tmp}/config", XDG_STATE_HOME=f"{tmp}/state", REVISH_TEST="1",
                       PATH=f"{ROOT / 'tests/bin'}:{os.environ['PATH']}")
            r = subprocess.run(["sh", str(ROOT / "scripts/bug-report.sh"), "the dock", "does not hide"], env=env,
                               capture_output=True, text=True, timeout=180)
            self.assertEqual(r.returncode, 0, r.stderr)
            folder = Path(r.stdout.strip().splitlines()[-1])
            self.assertEqual(folder.parent, Path(tmp) / "revish-bugs")
            self.assertEqual((folder / "what-happened.txt").read_text(), "the dock does not hide\n")
            self.assertIn("kernel:", (folder / "versions.txt").read_text())
            self.assertIn("END", (folder / "selfcheck.txt").read_text())
            self.assertIn("refusing", (folder / "shell-state.json").read_text())         # it never reached a real shell


if __name__ == "__main__":
    unittest.main()
