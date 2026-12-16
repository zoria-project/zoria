"""Notification EDIT handoff without starting a GUI or touching the clipboard."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

SCRIPT = Path(__file__).resolve().parents[1] / "scripts/edit-picture.sh"


class EditPicture(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.picture = self.root / "zdjęcie ' $(touch x) #1.png"
        self.picture.write_bytes(b"untouched")
        self.stub("notify-send")

    def stub(self, name):
        p = self.root / name
        p.write_text('#!/bin/sh\nprintf "%s\\n" "${0##*/}" "$@"\n')
        p.chmod(0o755)

    def invoke(self, path, status=0):
        proc = subprocess.run(["/bin/sh", SCRIPT, path], env={"PATH": str(self.root)},
                              capture_output=True, text=True)
        self.assertEqual(proc.returncode, status, proc.stderr)
        return proc.stdout.splitlines()

    def test_priority_and_arguments(self):
        for editor in ["pinta", "gimp", "krita", "satty", "swappy"]:
            self.stub(editor)
            flags = ["-f"] if editor in ("satty", "swappy") else []
            self.assertEqual(self.invoke(self.picture), [editor, *flags, str(self.picture)])
            self.assertEqual(self.picture.read_bytes(), b"untouched")

    def test_missing_editor(self):
        self.assertIn("Swappy", self.invoke(self.picture, 1)[-1])

    def test_missing_or_nonlocal_picture(self):
        self.stub("swappy")
        for path in (self.root / "gone.png", self.root, "https://example.com/a.png", "-f"):
            self.assertEqual(self.invoke(path, 1)[0], "notify-send")


if __name__ == "__main__":
    unittest.main()
