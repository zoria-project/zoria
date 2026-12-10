"""The dock's Trash (ROADMAP 50): scripts/open-folder.sh opens trash:/// in the file manager, never through xdg-open.

Every file manager and xdg-open here is a stand-in that writes down how it was called; the PATH holds only those and
the few tools the script needs, so no real program starts. Home and the XDG folders are temporary."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "scripts/open-folder.sh"
TOOLS = ("sh", "sed", "head", "dirname", "mkdir", "cat", "pwd")


class OpenTrash(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.home = Path(self.tmp.name)
        self.bin = self.home / "bin"
        self.bin.mkdir()
        self.calls = self.home / "calls"
        for tool in TOOLS:
            if shutil.which(tool):
                (self.bin / tool).symlink_to(shutil.which(tool))

    def tearDown(self):
        self.tmp.cleanup()

    def stub(self, name):
        p = self.bin / name
        p.write_text('#!/bin/sh\necho "%s $*" >> "%s"\n' % (name, self.calls))
        p.chmod(0o755)

    def run_open(self, *args, settings=None):
        cfg = self.home / ".config"
        (cfg / "revish").mkdir(parents=True, exist_ok=True)
        if settings is not None:
            (cfg / "revish/settings.json").write_text(settings)
        env = {"PATH": str(self.bin), "HOME": str(self.home), "XDG_CONFIG_HOME": str(cfg),
               "XDG_DATA_HOME": str(self.home / ".local/share"), "XDG_RUNTIME_DIR": str(self.home)}
        r = subprocess.run(["sh", str(SCRIPT), *args], env=env, capture_output=True, text=True, timeout=20)
        return r, (self.calls.read_text().splitlines() if self.calls.exists() else [])

    def test_each_file_manager_gets_its_own_trash(self):
        self.stub("xdg-open")
        for fm, want in (("nemo", "nemo trash:///"), ("dolphin", "dolphin trash:/"), ("thunar", "thunar trash:///"),
                         ("nautilus", "nautilus trash:///")):
            with self.subTest(fm=fm):
                self.stub(fm)
                if self.calls.exists():
                    self.calls.unlink()
                _, calls = self.run_open("--fm", fm, "trash:///")
                self.assertEqual(calls, [want])

    def test_configured_file_manager_is_read_from_settings(self):
        self.stub("xdg-open")
        self.stub("dolphin")
        _, calls = self.run_open("trash:///", settings='{"config.fileManager": "dolphin"}')
        self.assertEqual(calls, ["dolphin trash:/"])

    def test_missing_file_manager_falls_back_to_one_that_is_there(self):
        self.stub("xdg-open")
        self.stub("nemo")
        _, calls = self.run_open("--fm", "nowhere-fm", "trash:///")
        self.assertEqual(calls, ["nemo trash:///"])

    def test_unknown_file_manager_gets_the_trash_folder(self):
        self.stub("xdg-open")
        self.stub("spacefm")
        _, calls = self.run_open("--fm", "spacefm", "trash:")
        folder = self.home / ".local/share/Trash/files"
        self.assertEqual(calls, ["spacefm %s" % folder])
        self.assertTrue(folder.is_dir() and (self.home / ".local/share/Trash/info").is_dir())

    def test_system_choice_asks_gio_not_xdg_open(self):
        self.stub("xdg-open")
        self.stub("gio")
        _, calls = self.run_open("--fm", "system", "trash:///")
        self.assertEqual(calls, ["gio open trash:///"])

    def test_dock_hands_the_trash_to_the_script(self):
        dock = (ROOT / "modules/dock/Dock.qml").read_text()
        icons = (ROOT / "services/Icons.qml").read_text()
        self.assertIn('Icons.openFolder("trash:///")', dock)
        self.assertIn("open-folder.sh", icons)


if __name__ == "__main__":
    unittest.main()
