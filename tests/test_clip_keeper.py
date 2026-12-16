"""Feed actual keeper events without reading the session clipboard."""
from pathlib import Path
import os
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]


class Keeper(unittest.TestCase):
    def test_snapshot(self):
        with tempfile.TemporaryDirectory() as tmp:
            tool = Path(tmp) / "cliphist"
            tool.write_text('#!/bin/sh\ncat > "$HOME/stored"\n')
            tool.chmod(0o755)
            stored = Path(tmp) / "stored"
            def event(state, data, mode="snapshot"):
                env = dict(PATH=tmp + ":/usr/bin", HOME=tmp, CLIPBOARD_STATE=state)
                return subprocess.run(["sh", ROOT / "scripts/clip-keeper.sh", mode], env=env,
                                      input=data, capture_output=True, timeout=8, check=True).stdout
            for state in ("sensitive", "clear", "unknown"):
                self.assertEqual(event(state, b"private"), b"@\n")
                self.assertFalse(stored.exists())
            data = "aż 🐇\n\n".encode()
            self.assertEqual(event("data", data, "live"), b"@" + data.hex().encode() + b"\n")
            self.assertFalse(stored.exists())
            for value in (data, b"", b"x" * 1500000):
                self.assertEqual(event("data", value), b"@" + value[:1048577].hex().encode() + b"\n")
                self.assertEqual(stored.read_bytes(), value)


if __name__ == "__main__":
    unittest.main()
