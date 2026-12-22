"""SIPHON in a whole private session: a link handed over opens its window with nothing fetched, a download shows in the
shell, and the window wears the preset. The files come from a server on this machine.

    python3 tests/siphon_desktop.py
"""
import http.server
import json
import os
import subprocess
import sys
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402

SHOTS = ROOT / ".work/shots"
failures = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures.append(what)


def wait(f, seconds=10):
    end = time.time() + seconds
    while time.time() < end:
        if f():
            return True
        time.sleep(0.2)
    return False


class Slow(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Length", str(40 * 65536))
        self.end_headers()
        try:
            for _ in range(40):
                self.wfile.write(b"x" * 65536)
                time.sleep(0.01 if "quick" in self.path else 0.5)
        except OSError:
            pass

    def log_message(self, *a):
        pass


def main():
    subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "siphon"], check=True)
    SHOTS.mkdir(parents=True, exist_ok=True)
    httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Slow)
    httpd.daemon_threads = True
    threading.Thread(target=httpd.serve_forever, daemon=True).start()
    base = f"http://127.0.0.1:{httpd.server_address[1]}"
    with session("standard") as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

        def siphon():
            out = subprocess.run([str(ROOT / "bin/zoria-siphon"), "--state"], env=env, capture_output=True, text=True, timeout=20).stdout
            return json.loads(out or "{}")

        def listed():
            try:
                return [(j["title"], j["status"]) for j in json.loads(ipc("download", "list") or "[]")]
            except ValueError:
                return []

        # the session's own folder for downloads, before anything is fetched: the home is the real one
        conf = Path(env["XDG_CONFIG_HOME"]) / "siphon/siphon.json"
        wait(conf.exists)
        got = Path(env["ZORIA_WORK"]) / "got"
        subprocess.run([str(ROOT / "bin/zoria-siphon"), "--do"], input=json.dumps({"do": "set", "dir": str(got)}), env=env, text=True, stdout=subprocess.DEVNULL, timeout=20)
        if json.loads(conf.read_text()).get("dir") != str(got):
            print("FAILED: the session's own download folder could not be set")
            return 1
        check(siphon() == {}, "nothing of it runs before it is asked for")
        check(ipc("download", "prepare", f"{base}/a.iso") == "ready", "INDEX's handoff is taken")
        check(wait(lambda: siphon().get("open")), "and SIPHON's window opens")
        check(siphon().get("jobs") == [], "with nothing fetched")
        ipc("download", "add", f"{base}/slow.iso")
        check(wait(lambda: [s for _, s in listed()] == ["running"]), "a download shows in the shell")
        ipc("download", "add", f"{base}/quick.iso")
        check(wait(lambda: ("quick.iso", "done") in listed()), "a second one ends")
        check((got / "quick.iso").exists(), "in the session's own folder")
        ipc("panel", "close", "dl")
        wait(lambda: siphon().get("open") is False)
        ipc("action", "run", "ui:launcher")
        time.sleep(1.2)
        subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", "-d", "15", f"{base}/quick-typed.iso"], env=env, check=True)
        time.sleep(0.6)
        subprocess.run(["grim", str(SHOTS / "siphon-launcher.png")], env=env)
        subprocess.run(["wtype", "-k", "Return"], env=env, check=True)
        check(wait(lambda: ("quick-typed.iso", "done") in listed()), "Enter on a link in the launcher downloads it at once")
        check((got / "quick-typed.iso").exists() and siphon().get("open") is False, "with no window to go through")
        ipc("panel", "open", "dl")
        wait(lambda: siphon().get("open"))
        time.sleep(1.5)
        subprocess.run(["grim", str(SHOTS / "siphon-desktop.png")], env=env)
        ipc("panel", "close", "dl")
        check(wait(lambda: siphon().get("open") is False), "closed from the shell")
        check(siphon().get("running") == 1, "and the download goes on")
        ipc("panel", "toggle", "dl")
        check(wait(lambda: siphon().get("open") is True), "toggled back")
        pid = json.loads((Path(env["XDG_RUNTIME_DIR"]) / "siphon.json").read_text())["pid"]
        os.kill(pid, 15)
        check(wait(lambda: listed() == []), "ended, the shell's list is empty")
    httpd.shutdown()
    print("FAILED: " + "; ".join(failures) if failures else "all good")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
