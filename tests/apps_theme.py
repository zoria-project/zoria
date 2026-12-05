#!/usr/bin/env python3
"""DRAGNET and GLOAM follow the desktop's look, in a private labwc session (tests/lsession.py): the shell writes the
theme to $XDG_STATE_HOME/revish/app-theme.json (services/AppTheme.qml), both apps start in it, and when the preset
changes under them they restyle without a restart. Their sockets, profiles and caches are the session's own (TMPDIR,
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
    """An app's command line: DRAGNET is a program (bin/revish-dragnet), GLOAM still a script."""
    if (ROOT / f"tools/apps/{name}.cpp").exists():
        return [str(ROOT / f"bin/revish-{name}"), *args]
    return [sys.executable, str(ROOT / f"scripts/{name}.py"), *args]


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
        work = Path(env["REVISH_WORK"])
        theme_file = work / "state/revish/app-theme.json"
        media = work / "media"
        for d in ("Videos", "Music", "Pictures"):
            (media / d).mkdir(parents=True, exist_ok=True)
        subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "lavfi", "-i", "testsrc2=size=320x180", "-frames:v", "1",
                        str(media / "Pictures/test card.png")], check=False)
        (work / "config/gloam").mkdir(parents=True, exist_ok=True)
        (work / "config/gloam/config.json").write_text(json.dumps({"roots": {k: [str(media / d)] for k, d in
                                                                              (("video", "Videos"), ("music", "Music"), ("image", "Pictures"))}}))
        (work / "config/user-dirs.dirs").write_text(f'XDG_DOWNLOAD_DIR="{work}/dl"\n')
        (work / "dl").mkdir()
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
        check(t.get("dark") is False and t.get("bg", "#000000") > "#a0a0a0", f"the shell writes SKY GLASS's light theme ({t.get('bg')})")
        apps = []
        for name in ("dragnet", "gloam"):
            apps.append(subprocess.Popen(app(name), env=app_env,
                                         stdout=open(work / f"{name}.log", "w"), stderr=subprocess.STDOUT))
            time.sleep(12 if name == "dragnet" else 8)
            subprocess.run(["grim", str(SHOTS / f"apps-{name}-sky-glass.png")], env=env)
            subprocess.run(app(name, "--hide"), env=app_env, timeout=20)
            time.sleep(1)
        check(all(a.poll() is None for a in apps), "both apps are running")

        ipc("action", "preset", "GHOST")
        t = settled(lambda t: t.get("dark") is True and t.get("preset") == "GHOST")
        check(t.get("dark") is True and t.get("preset") == "GHOST", "the preset change rewrites the theme (GHOST, dark)")
        time.sleep(2)
        for name in ("dragnet", "gloam"):
            subprocess.run(app(name, "--show"), env=app_env, timeout=20)
            time.sleep(3)
            subprocess.run(["grim", str(SHOTS / f"apps-{name}-ghost.png")], env=env)
            subprocess.run(app(name, "--hide"), env=app_env, timeout=20)
            time.sleep(1)
        check(all(a.poll() is None for a in apps), "both apps restyled without falling over")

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
        for name in ("dragnet", "gloam"):
            log = (work / f"{name}.log").read_text(errors="replace")
            bad = [l for l in log.splitlines() if "Traceback" in l or "Error" in l and "GL" not in l and "dbus" not in l.lower()]
            check(not bad, f"{name} logs no errors" + (": " + bad[0] if bad else ""))
        subprocess.run(app("gloam", "--quit"), env=app_env, timeout=20)
        for a in apps:
            try:
                a.wait(10)
            except subprocess.TimeoutExpired:
                a.kill()
    print("apps theme: " + ("all good" if not failures else f"{len(failures)} failed"))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
