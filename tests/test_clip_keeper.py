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

    def test_an_emptied_clipboard_is_given_back_only_when_it_stays_empty(self):
        """ROADMAP 200: a browser clears the selection and offers the new one; the keeper must not put the last copy
        over it. Only a clipboard that is still empty a moment later gets the last copy back."""
        with tempfile.TemporaryDirectory() as tmp:
            def tool(name, body):
                (Path(tmp) / name).write_text("#!/bin/sh\n" + body)
                (Path(tmp) / name).chmod(0o755)
            tool("cliphist", 'case "$1" in list) printf "7\\tlast copy\\n" ;; decode) cut -f2- ;; esac\n')
            tool("wl-copy", 'cat > "$HOME/given-back"\n')
            given = Path(tmp) / "given-back"
            def nil(offer):
                tool("wl-paste", 'exit 0\n' if offer else 'echo "Nothing is copied" >&2; exit 1\n')
                env = dict(PATH=tmp + ":/usr/bin", HOME=tmp, CLIPBOARD_STATE="nil", CLIP_KEEPER_SETTLE="0")
                subprocess.run(["sh", ROOT / "scripts/clip-keeper.sh", "snapshot"], env=env, input=b"", capture_output=True,
                               timeout=8, check=True)
            nil(offer=True)                          # the browser's new copy is there already
            self.assertFalse(given.exists())
            nil(offer=False)                         # its owner went away: the last copy comes back
            self.assertEqual(given.read_text(), "last copy\n")


if __name__ == "__main__":
    unittest.main()
