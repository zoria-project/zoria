#!/usr/bin/env python3
"""A stranger's words are letters to the shell and nothing else: a window, a notification and a song named
<img src="http://127.0.0.1:PORT/..."> are shown in the bar, the dock, the window switcher, the launcher, the popups, the
notification centre and the media card, and a server on that port must hear nothing. (A QML Text that is not told its
format guesses at markup, and fetches the picture: components/Txt.qml, tests/test_qml_rules.py.)

    python3 tests/strangers_words.py [PRESET...]
"""
import http.server
import subprocess
import sys
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402
from wsession import session  # noqa: E402

SHOTS = ROOT / "tests/out"
SHOTS.mkdir(exist_ok=True)
heard, fails = [], []


class Ear(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        heard.append(self.path)
        self.send_error(404)

    def log_message(self, *a):
        pass


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Ear)
threading.Thread(target=server.serve_forever, daemon=True).start()


def named(what):
    return f'<img src="http://127.0.0.1:{server.server_port}/{what}"> <b>{what}</b>'


for preset in sys.argv[1:] or ("GHOST", "CIRRUS"):
    heard.clear()
    with session(preset, extra={"config.crtEffects": False}) as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def picture(name):
            subprocess.run(["grim", str(SHOTS / f"strangers-{preset.lower()}-{name}.png")], env=env, check=True)

        time.sleep(3)
        mine = [subprocess.Popen(["foot", "-T", named(f"window{i}"), "sleep", "600"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL) for i in (1, 2)]
        mine.append(subprocess.Popen([sys.executable, str(ROOT / "tests/mpris_stub.py"), "/nowhere.flac", named("song")], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
        try:
            time.sleep(1.5)
            for i in (1, 2):
                subprocess.run(["notify-send", "-a", named("application"), named(f"notice{i}"), named("message")], env=env, timeout=30)
            time.sleep(1.5)
            picture("desktop")
            ipc("action", "run", "switch:next")
            time.sleep(1)
            check('"open":true' in ipc("action", "switcher"), f"{preset}: the window switcher is open")
            picture("switcher")
            subprocess.run(["wtype", "-k", "Escape", "-k", "Escape"], env=env, check=True)       # wtype drops its first key
            time.sleep(0.5)
            ipc("control", "toggle")
            time.sleep(2)
            picture("control")
            ipc("control", "toggle")
            ipc("launcher", "toggle")
            time.sleep(1)
            subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", "-d", "40", "window"], env=env, check=True)
            time.sleep(1.5)
            picture("launcher")
            check(not heard, f"{preset}: nothing was fetched for a name" + (f": {sorted(set(heard))}" if heard else ""))
        finally:
            for p in mine:
                p.terminate()
print("strangers' words: " + ("all good" if not fails else f"{len(fails)} failed"))
sys.exit(bool(fails))
