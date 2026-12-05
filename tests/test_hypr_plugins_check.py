"""scripts/build-hyprland-plugins.sh --check / --if-stale, against a fake Hyprland (nothing is cloned or compiled)."""
import os
import stat
import subprocess
import tempfile
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "scripts/build-hyprland-plugins.sh"
NOW, OLD = "a" * 40, "b" * 40


class PluginCheckTests(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="revish-hyprplugins-"))
        self.addCleanup(lambda: __import__("shutil").rmtree(self.tmp, ignore_errors=True))
        bin_dir = self.tmp / "bin"
        bin_dir.mkdir()
        # Every build tool is a stub; pkg-config says the headers are missing, so a rebuild stops right there, cleanly.
        stubs = {"Hyprland": f'echo "Hyprland 0.56.0 built from branch main at commit {NOW} (test)"',
                 "git": "exit 0", "g++": "exit 0", "make": "exit 0", "pkg-config": "exit 1"}
        for name, body in stubs.items():
            f = bin_dir / name
            f.write_text("#!/bin/sh\n" + body + "\n")
            f.chmod(f.stat().st_mode | stat.S_IXUSR)
        self.dest = self.tmp / "plugins"
        self.env = dict(os.environ, PATH=f"{bin_dir}:{os.environ['PATH']}", REVISH_HYPR_PLUGINS=str(self.dest),
                        XDG_CACHE_HOME=str(self.tmp / "cache"))

    def run_script(self, flag):
        return subprocess.run(["sh", str(SCRIPT), flag], env=self.env, capture_output=True, text=True)

    def built(self, commit):
        self.dest.mkdir(exist_ok=True)
        for name in ("hyprbars.so", "borders-plus-plus.so"):
            (self.dest / name).write_text("")
        (self.dest / "built-for").write_text(commit + "\n")

    def test_never_built_is_left_alone(self):
        for flag in ("--check", "--if-stale"):
            result = self.run_script(flag)
            self.assertEqual(result.returncode, 0, result.stdout)
            self.assertIn("never built", result.stdout)

    def test_current_plugins_are_fine(self):
        self.built(NOW)
        for flag in ("--check", "--if-stale"):
            result = self.run_script(flag)
            self.assertEqual((result.returncode, "up to date" in result.stdout), (0, True), result.stdout)

    def test_stale_plugins_fail_the_check_and_start_a_rebuild(self):
        self.built(OLD)
        check = self.run_script("--check")
        self.assertEqual(check.returncode, 1)
        self.assertIn("stale", check.stdout)
        rebuild = self.run_script("--if-stale")
        self.assertIn("stale", rebuild.stdout)
        self.assertIn("headers are missing", rebuild.stdout)       # got as far as the build's own preflight

    def test_a_missing_plugin_file_counts_as_stale(self):
        self.built(NOW)
        (self.dest / "hyprbars.so").unlink()
        self.assertEqual(self.run_script("--check").returncode, 1)


if __name__ == "__main__":
    unittest.main()
