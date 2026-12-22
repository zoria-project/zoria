#!/usr/bin/env python3
"""TRAWL's tabs and bookmarks in the launcher (services/Trawl.qml, ROADMAP 216), and never its history, with the real TRAWL in a private
Wayfire session and pages served on this machine: with none running a bookmark is found and opened; with one running a
tab that waits asleep is gone to, not opened again. A title with markup in it is letters and nothing else, in each way the
launcher draws its results. The pictures: tests/out/launcher-trawl-*.png.

    python3 tests/launcher_trawl.py
"""
import http.server
import json
import os
import signal
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT, fixed_apps  # noqa: E402
from wsession import session  # noqa: E402

SHOTS = ROOT / "tests/out"
SHOTS.mkdir(exist_ok=True)
TRAWL = ROOT / "bin/zoria-dragnet"
fails, asked = [], []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


class Pages(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        asked.append(self.path)
        name = {"/moonstone": "Moonstone quarry", "/burrow": "Burrow of the hare", "/first": "First page"}.get(self.path)
        self.send_response(200 if name else 404)
        self.send_header("Content-Type", "text/html")
        self.end_headers()
        self.wfile.write(f"<title>{name}</title><h1>{name}".encode())

    def log_message(self, *a):
        pass


def until(what, seconds=12):
    end = time.time() + seconds
    while time.time() < end:
        if what():
            return True
        time.sleep(0.1)
    return False


def end_trawl(run):
    """the TRAWL of this session only, known by its runtime folder: the user's own runs from the same file"""
    for p in Path("/proc").iterdir():
        try:
            if p.name.isdigit() and (p / "comm").read_text().startswith("zoria-dragnet") and f"XDG_RUNTIME_DIR={run}".encode() in (p / "environ").read_bytes().split(b"\0"):
                os.kill(int(p.name), signal.SIGTERM)
        except (OSError, ValueError):
            pass


server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Pages)
threading.Thread(target=server.serve_forever, daemon=True).start()
site = f"http://127.0.0.1:{server.server_port}"
if not TRAWL.exists():
    sys.exit("bin/zoria-dragnet is not built: sh scripts/build-apps.sh --only dragnet")

with tempfile.TemporaryDirectory(prefix="zoria-ltrawl-") as work, session("GHOST", extra={"config.crtEffects": False}, env_extra=fixed_apps(work)) as env:
    keep, data = Path(env["XDG_CONFIG_HOME"]) / "dragnet", Path(env["XDG_DATA_HOME"]) / "dragnet"
    keep.mkdir(parents=True, exist_ok=True), data.mkdir(parents=True, exist_ok=True)
    (keep / "bookmarks.txt").write_text(f"{site}/moonstone Moonstone quarry\n")
    (keep / "settings.json").write_text(json.dumps({"lists": [], "block": False, "search": site + "/found?q=%s"}))
    (keep / "state.json").write_text(json.dumps({"windows": [{"w": 900, "h": 500, "tree": [{"u": f"{site}/first", "t": "First page"}, {"u": f"{site}/burrow", "t": "Burrow of the hare"}]}]}))
    (data / "history.json").write_text(json.dumps({f"{site}/warren/{i}": [f"Warren map {i}", i + 1, int(time.time()) - 3600 * i] for i in range(3)}))

    def ipc(*a):
        return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

    def typed(text, wait):
        ipc("launcher", "toggle")
        time.sleep(1)
        subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", "-d", "40", text], env=env, check=True)
        time.sleep(wait)
        subprocess.run(["grim", str(SHOTS / f"launcher-trawl-{text.replace('/', '_')}.png")], env=env, check=True)

    def press(name):
        subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", "-k", name], env=env, check=True)

    def tabs(words):
        got = subprocess.run([str(TRAWL), "--find", words], env=env, capture_output=True, text=True, timeout=20).stdout
        return [x["title"] for x in json.loads(got)["found"] if x["kind"] == "tab"]

    try:
        time.sleep(4)
        typed("warren", 1.5)
        press("Escape")
        time.sleep(0.5)
        check(not asked, "typing opens nothing")
        found = subprocess.run([str(TRAWL), "--find", "warren"], env=env, capture_output=True, text=True, timeout=20).stdout
        check(json.loads(found)["found"] == [], "a page of the history is told to nobody")
        typed("moonstone", 1.5)
        press("Return")
        check(until(lambda: "/moonstone" in asked), "none running: its bookmark is found and Enter opens it")
        check(until(lambda: tabs("moonstone") == ["Moonstone quarry"]), "in a tab of the TRAWL that started")
        before = len(tabs("127.0.0.1"))
        check(before == 3 and "/burrow" not in asked, f"beside the earlier session's, one of them asleep ({before})")
        typed("burrow", 0.6)
        press("Return")
        check(until(lambda: "/burrow" in asked), "running: Enter on the sleeping tab goes to it, and it wakes")
        time.sleep(1)
        check(len(tabs("127.0.0.1")) == before, "it is not opened again")
        subprocess.run(["grim", str(SHOTS / "launcher-trawl-there.png")], env=env, check=True)
        # words that look like an address: the page, then the search, both after what is here; Enter takes the row it says
        def rows():
            return json.loads(ipc("launcher", "rows") or "[]")
        asked.clear()
        typed("localhost:1", 0.8)
        check([r[1] for r in rows()][-2:] == ["open  localhost:1", "search the web for  “localhost:1”"], f"an address has two rows: {rows()}")
        press("Escape")
        time.sleep(0.5)
        typed("node.js", 0.8)
        check([r[1] for r in rows()][-2:] == ["open  node.js", "search the web for  “node.js”"], f"node.js has two rows: {rows()}")
        subprocess.run(["wtype", "-k", "Shift_L", "-s", "300"] + ["-k", "Down"] * len(rows()), env=env, check=True)
        time.sleep(0.5)
        subprocess.run(["grim", str(SHOTS / "launcher-trawl-node.png")], env=env, check=True)
        press("Return")
        check(until(lambda: any(x.startswith("/found?q=node.js") for x in asked)), f"the second searches for the words: {asked}")
        time.sleep(1)
        typed("fire", 0.8)
        kinds = [r[0] for r in rows()]
        check("app" in kinds and kinds[-1] == "web" and kinds.index("app") < kinds.index("web") and kinds.count("web") == 1, f"an application first, the web last: {rows()}")
        press("Escape")
        time.sleep(0.5)
        typed("/etc", 0.8)
        check([r[0] for r in rows()][-2:] == ["path", "web"], f"a path before the web: {rows()}")
        press("Escape")
        time.sleep(0.5)
        typed("hare", 0.8)                                # the tab in front: its window is in the list, and is enough
        press("Escape")
    finally:
        end_trawl(env["XDG_RUNTIME_DIR"])
    log = (Path(env["ZORIA_WORK"]) / "qs2.log").read_text(errors="replace")
    bad = [x for x in log.splitlines() if any(n in x for n in ("Trawl.qml", "Launcher.qml", "IdentCard", "ocket")) and ("WARN" in x or "ERROR" in x)]
    check(not bad, "nothing in the log about it" + ("" if not bad else ": " + bad[0]))

# a stranger's title: were it taken for markup, the shell would fetch the picture it names
for look in ("palette", "deck", "looking-glass"):
    asked.clear()
    with tempfile.TemporaryDirectory(prefix="zoria-ltrawl-") as work, session("GHOST", extra={"config.crtEffects": False, "config.launcherStyle": look}, env_extra=fixed_apps(work)) as env:
        keep = Path(env["XDG_CONFIG_HOME"]) / "dragnet"
        keep.mkdir(parents=True, exist_ok=True)
        (keep / "bookmarks.txt").write_text(f'{site}/heron <img src="{site}/spy"> <b>Night</b> heron\n')
        time.sleep(3)
        subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "launcher", "toggle"], env=env, capture_output=True, timeout=30)
        time.sleep(1)
        subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", "-d", "40", "heron"], env=env, check=True)
        time.sleep(1.5)
        subprocess.run(["grim", str(SHOTS / f"launcher-trawl-markup-{look}.png")], env=env, check=True)
        check(not asked, f"{look}: a title's markup is only letters" + (f" ({asked})" if asked else ""))
        # that it was there to be drawn at all: Enter opens it
        subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", "-k", "Return"], env=env, check=True)
        check(until(lambda: "/heron" in asked), f"{look}: and it was in the list")
        end_trawl(env["XDG_RUNTIME_DIR"])
print("launcher and TRAWL: " + ("all good" if not fails else f"{len(fails)} failed"))
sys.exit(bool(fails))
