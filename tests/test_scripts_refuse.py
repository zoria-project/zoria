"""Small scripts that are handed a word and must not do more with it than meant."""
import os
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class Refuse(unittest.TestCase):
    def test_stopping_a_job_never_reaches_every_process(self):
        """kill -- -1 is every process you have. The script runs with a kill that only writes down what it was asked."""
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            (d / "kill").write_text(f"#!/bin/sh\necho \"$@\" >> {d}/asked\nexit 1\n")
            (d / "kill").chmod(0o755)
            text = (ROOT / "scripts/job-kill.sh").read_text()
            self.assertIn("/usr/bin/kill", text)
            (d / "job-kill.sh").write_text(text.replace("/usr/bin/kill", str(d / "kill")))
            for word in ("", "0", "1", "00", "-1", "12x"):
                self.assertEqual(subprocess.run(["sh", str(d / "job-kill.sh"), word]).returncode, 2, word)
            self.assertFalse((d / "asked").exists())
            subprocess.run(["sh", str(d / "job-kill.sh"), "4321"], check=True)
            self.assertEqual((d / "asked").read_text(), "-INT -- -4321\n")

    def test_the_greeter_starts_a_session_by_its_name_only(self):
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            (d / "sessions").mkdir()
            for where in (d / "evil.desktop", d / "sessions/good.desktop"):
                where.write_text(f"[Desktop Entry]\nExec=touch {d}/{where.stem}.ran\n")
            env = {**os.environ, "ZORIA_GREETER_SESSIONS": str(d / "sessions"), "XDG_STATE_HOME": str(d / "state")}
            for name in ("../evil", str(d / "evil"), "", ".."):
                self.assertNotEqual(subprocess.run(["sh", str(ROOT / "greeter/session.sh"), name], env=env, stderr=subprocess.DEVNULL).returncode, 0, name)
            subprocess.run(["sh", str(ROOT / "greeter/session.sh"), "good"], env=env, check=True)
            self.assertEqual(sorted(p.name for p in d.glob("*.ran")), ["good.ran"])


if __name__ == "__main__":
    unittest.main()
