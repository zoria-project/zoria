"""Simulate the complete SDDM install in an isolated tree with a stand-in sudo."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class SddmSetup(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        home = self.home = Path(tmp.name)
        (home / "scripts").mkdir()
        (home / "bin").mkdir()
        for name in ("assets", "presets", "integrations"):
            (home / name).symlink_to(ROOT / name)
        (home / "bin/revish-helper").symlink_to(ROOT / "bin/revish-helper")
        self.script = home / "scripts/install-sddm.sh"
        source = (ROOT / "scripts/install-sddm.sh").read_text()
        self.script.write_text(source.replace("/usr/share/sddm", str(home / "share")).replace("/etc/sddm", str(home / "etc/sddm")))
        self.theme = home / "share/themes/revish"
        self.override = home / "etc/sddm.conf.d/zz-revish.conf"
        self.env = dict(PATH=f"{home}/bin:/usr/bin", HOME=str(home), REVISH_BASE_CONFIG_HOME=str(home))
        (home / "revish").mkdir()
        (home / "revish/preset").write_text("attache")
        for cmd, code in {"sddm": "exit 0", "pacman": "exit 1",
                          "sudo": 'case "$*" in *"$HOME/"*) ;; *) exit 99;; esac\nexec "$@"'}.items():
            f = home / "bin" / cmd
            f.write_text("#!/bin/sh\n" + code + "\n")
            f.chmod(0o755)

    def invoke(self, *args, success=True):
        result = subprocess.run(["sh", self.script, *args], env=self.env, text=True, capture_output=True)
        self.assertEqual(result.returncode == 0, success, result.stderr)

    def test_installer_theme_only(self):
        installer = self.home / "install.sh"
        installer.write_text((ROOT / "install.sh").read_text())
        for options in (["--plan"], ["--yes"], []):
            result = subprocess.run(["sh", installer, "--sddm-only", *options],
                                    env=self.env, text=True, capture_output=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(self.override.exists(), not options)
        self.assertIn("font=BlexMono Nerd Font", (self.theme / "theme.conf.user").read_text())
        self.assertFalse((self.home / ".config/hypr").exists())

    def test_apply_and_restore(self):
        self.invoke("--apply")
        self.assertEqual(self.override.read_text(), "[Theme]\nCurrent=revish\n")
        conf = (self.theme / "theme.conf.user").read_text()
        self.assertIn("title=ZORIA", conf)
        self.assertIn("font=BlexMono Nerd Font", conf)
        self.assertTrue((self.theme / "background.png").stat().st_size)
        self.invoke("--restore")
        self.assertFalse(self.override.exists())

    def test_foreign_override_is_preserved(self):
        self.override.parent.mkdir(parents=True)
        self.override.write_text("[Theme]\nCurrent=breeze\n")
        for action in ["--apply", "--restore"]:
            self.invoke(action, success=False)
        self.assertIn("breeze", self.override.read_text())

    def test_failure_does_not_activate(self):
        (self.home / "bin/sudo").write_text("#!/bin/sh\nexit 1\n")
        self.invoke("--apply", success=False)
        self.assertFalse(self.override.exists())


if __name__ == "__main__":
    unittest.main()
