"""TRAWL (bin/zoria-dragnet) on its own, with no shell to answer (ROADMAP 10, the seams): a download still lands in the
download folder of user-dirs.dirs, and SIPHON is asked once, not once a second for as long as it runs.

Offscreen, in a made-up home and runtime; Quickshell is a stand-in that answers as it does with no shell running."""
import http.server
import os
import subprocess
import tempfile
import threading
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TRAWL = ROOT / "bin/zoria-dragnet"


@unittest.skipUnless(TRAWL.exists(), "needs bin/zoria-dragnet (scripts/build-apps.sh)")
class TrawlAlone(unittest.TestCase):
    def test_a_download_without_a_shell(self):
        with tempfile.TemporaryDirectory(prefix="zt", dir="/tmp") as t:
            t = Path(t)
            home, run, stub = t / "home", t / "run", t / "bin"
            (home / ".config").mkdir(parents=True)
            run.mkdir(mode=0o700)
            stub.mkdir()
            (home / ".config/user-dirs.dirs").write_text('XDG_DOWNLOAD_DIR="$HOME/dl"\n')
            calls = t / "qs.log"
            (stub / "qs").write_text(f'#!/bin/sh\necho "$*" >> "{calls}"\necho "No running instances for x" >&2\nexit 255\n')
            (stub / "notify-send").write_text("#!/bin/sh\n")
            for f in stub.iterdir():
                f.chmod(0o755)
            served = t / "served"
            served.mkdir()
            payload = os.urandom(3 * 1024 * 1024)
            (served / "payload.bin").write_bytes(payload)
            handler_quiet = type("Quiet", (http.server.SimpleHTTPRequestHandler,), {"log_message": lambda *a: None})
            httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), lambda *a, **k: handler_quiet(*a, directory=str(served), **k))
            threading.Thread(target=httpd.serve_forever, daemon=True).start()
            self.addCleanup(httpd.shutdown)
            env = {k: v for k, v in os.environ.items() if not k.startswith(("WAYLAND", "DISPLAY", "DBUS_SESSION", "ZORIA_", "REVISH_", "ZAIAC_"))}
            env.update(HOME=str(home), XDG_RUNTIME_DIR=str(run), TMPDIR=str(t), PATH=f"{stub}:/usr/bin:/bin", QT_QPA_PLATFORM="offscreen",
                       XDG_CONFIG_HOME=str(home / ".config"), XDG_DATA_HOME=str(home / ".local/share"), XDG_CACHE_HOME=str(home / ".cache"),
                       DRAGNET_SELFTEST="10000")
            url = f"http://127.0.0.1:{httpd.server_address[1]}/payload.bin"
            r = subprocess.run([str(TRAWL), "--open", url], env=env, capture_output=True, text=True, timeout=90)
            self.assertEqual(r.returncode, 0, r.stderr[-2000:])
            self.assertEqual((home / "dl/payload.bin").read_bytes(), payload)
            asked = calls.read_text().splitlines() if calls.exists() else []
            self.assertEqual(len(asked), 1, asked)
            self.assertIn("download report dragnet:", asked[0])


if __name__ == "__main__":
    unittest.main()
