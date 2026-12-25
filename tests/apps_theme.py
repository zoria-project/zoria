#!/usr/bin/env python3
"""DRAGNET follows the desktop's look, in a private labwc session (tests/lsession.py): the shell writes the
theme to $XDG_STATE_HOME/zoria/app-theme.json (services/AppTheme.qml), it starts in it, and when the preset
changes under it, it restyles without a restart (GLOAM was tested here too until it became a project of its own,
2026-12-09). Its socket, profile and cache are the session's own (TMPDIR,
XDG_DATA_HOME), so nothing of yours is read or touched; screenshots go to .work/shots/apps-*.png for a look.

    python3 tests/apps_theme.py
"""
import json
import os
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import session  # noqa: E402
from shots import ROOT  # noqa: E402

SHOTS = ROOT / ".work/shots"


def app(name, *args):
    """An app's command line (bin/zoria-NAME)."""
    return [str(ROOT / f"bin/zoria-{name}"), *args]


def main():
    failures = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what)
        if not ok:
            failures.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    built = subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale"], capture_output=True, text=True)
    check(built.returncode == 0, "the apps build (scripts/build-apps.sh)" + (": " + built.stderr[-400:] if built.returncode else ""))
    with session("sky-glass") as env:
        work = Path(env["ZORIA_WORK"])
        theme_file = work / "state/zoria/app-theme.json"
        media = work / "media"
        for d in ("Videos", "Music", "Pictures"):
            (media / d).mkdir(parents=True, exist_ok=True)
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "lavfi", "-i", "testsrc2=size=320x180", "-frames:v", "1",
                        str(media / "Pictures/test card.png")], check=False)
        (work / "config").mkdir(exist_ok=True)                  # the shell makes it too, a moment later on a busy machine
        (work / "config/user-dirs.dirs").write_text(f'XDG_DOWNLOAD_DIR="{work}/dl"\n')
        (work / "dl").mkdir()
        (work / "config/dragnet").mkdir()                       # a TRAWL that fetches no filter lists: tests ask nobody outside
        (work / "config/dragnet/settings.json").write_text('{"lists":[]}')
        app_env = {**env, "TMPDIR": str(work), "XDG_DATA_HOME": str(work / "data"), "QT_QPA_PLATFORM": "wayland",
                   "QTWEBENGINE_CHROMIUM_FLAGS": "--disable-gpu"}

        def theme(tries=40):
            for _ in range(tries):
                try:
                    return json.loads(theme_file.read_text())
                except (OSError, ValueError):
                    time.sleep(0.5)
            return {}

        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def settled(want, secs=20):
            """The theme once it says what is wanted. The file is written a moment after a change, and the session's first,
            empty start leaves the built-in look in it until the real one is written: what the apps follow is where it ends."""
            end = time.time() + secs
            t = theme()
            while not want(t) and time.time() < end:
                time.sleep(0.3)
                t = theme()
            return t

        t = settled(lambda t: t.get("dark") is False)
        check(t.get("dark") is False and t.get("bg", "#000000") > "#a0a0a0", f"the shell writes CIRRUS's light theme ({t.get('bg')})")
        face = str(media / "Pictures/test card.png")               # your picture, for whom zoria-portal asks you to show it
        ipc("action", "avatar", face)
        named = settled(lambda t: t.get("picture")).get("picture", "")      # the shell's own copy of it
        check("/avatar-" in named and Path(named).read_bytes() == Path(face).read_bytes(), f"the picture you chose is named there ({named})")
        ipc("action", "avatar", "")
        check(settled(lambda t: t.get("picture") == "").get("picture") == "", "and taken back, it is not")
        apps = []
        for name in ("dragnet",):
            apps.append(subprocess.Popen(app(name), env=app_env,
                                         stdout=open(work / f"{name}.log", "w"), stderr=subprocess.STDOUT))
            time.sleep(12 if name == "dragnet" else 8)
            subprocess.run(["grim", str(SHOTS / f"apps-{name}-sky-glass.png")], env=env)
            subprocess.run(app(name, "--hide"), env=app_env, timeout=20)
            time.sleep(1)
        check(all(a.poll() is None for a in apps), "the app is running")

        ipc("action", "preset", "GHOST")
        t = settled(lambda t: t.get("dark") is True and t.get("preset") == "GHOST")
        check(t.get("dark") is True and t.get("preset") == "GHOST", "the preset change rewrites the theme (GHOST, dark)")
        time.sleep(2)
        for name in ("dragnet",):
            subprocess.run(app(name, "--show"), env=app_env, timeout=20)
            time.sleep(3)
            subprocess.run(["grim", str(SHOTS / f"apps-{name}-ghost.png")], env=env)
            subprocess.run(app(name, "--hide"), env=app_env, timeout=20)
            time.sleep(1)
        check(all(a.poll() is None for a in apps), "it restyled without falling over")

        # a download in DRAGNET shows in SIPHON (a local server; the session's own download folder)
        import http.server
        import threading
        served = work / "served"
        served.mkdir()
        (served / "payload.bin").write_bytes(os.urandom(2 * 1024 * 1024))
        handler = lambda *a, **k: http.server.SimpleHTTPRequestHandler(*a, directory=str(served), **k)
        httpd = http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler)
        threading.Thread(target=httpd.serve_forever, daemon=True).start()
        url = f"http://127.0.0.1:{httpd.server_address[1]}/payload.bin"
        subprocess.run(app("dragnet", "--open", url), env=app_env, timeout=20)
        jobs = []
        for _ in range(40):
            try:
                jobs = json.loads(ipc("download", "list") or "[]")
            except ValueError:
                jobs = []
            if any(j["status"] == "done" for j in jobs):
                break
            time.sleep(0.5)
        httpd.shutdown()
        got = [j for j in jobs if j["tool"] == "dragnet"]
        check(got and got[-1]["status"] == "done" and got[-1]["title"] == "payload.bin", "DRAGNET's download is listed in SIPHON, done: " + json.dumps(got))
        check((work / "dl/payload.bin").exists(), "and it went to the download folder of user-dirs.dirs")
        for name in ("dragnet",):
            log = (work / f"{name}.log").read_text(errors="replace")
            bad = [l for l in log.splitlines() if "Traceback" in l or "Error" in l and "GL" not in l and "dbus" not in l.lower()]
            check(not bad, f"{name} logs no errors" + (": " + bad[0] if bad else ""))
        for a in apps:
            a.terminate()
            try:
                a.wait(10)
            except subprocess.TimeoutExpired:
                a.kill()
    print("apps theme: " + ("all good" if not failures else f"{len(failures)} failed"))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
