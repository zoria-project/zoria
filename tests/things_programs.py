#!/usr/bin/env python3
"""The four entries of STYX's one menu that end in another program (ROADMAP 214): Download, Send…, Search the web and Show in
folder, chosen with the keyboard in a private Wayfire session. The programs are the real SIPHON, RAVEN, TRAWL and INDEX, in a
home folder of the test's own; what they fetch and search is this test's own server, the other computer is a second RAVEN,
and nothing leaves this machine.

    python3 tests/things_programs.py
"""
import http.server
import json
import os
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path
from urllib.parse import parse_qs, urlparse

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from shots import ROOT  # noqa: E402
from test_raven import Bird, free_port  # noqa: E402
from wsession import session  # noqa: E402

SHOTS = ROOT / ".work/shots"
PLAN = b"the plan\n" * 5000
fails, asked = [], []


class Site(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        asked.append(self.path)
        there = not self.path.startswith("/gone")
        body = PLAN if "plan" in self.path else b"<title>found</title>found"
        self.send_response(200 if there else 404)
        self.send_header("Content-Type", "application/pdf" if "plan" in self.path else "text/html")
        self.send_header("Content-Length", str(len(body) if there else 0))
        self.end_headers()
        if there:
            self.wfile.write(body)

    do_HEAD = do_GET

    def log_message(self, *a):
        pass


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)
    return ok


def main():
    SHOTS.mkdir(parents=True, exist_ok=True)
    server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Site)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    site = f"http://127.0.0.1:{server.server_address[1]}"
    tmp = tempfile.TemporaryDirectory(prefix="zoria-programs-", ignore_cleanup_errors=True)
    base = Path(tmp.name)
    home, data = base / "home", base / "data"
    for d in (home / "Downloads", data):
        d.mkdir(parents=True)
    opened = base / "opened"                             # nothing here opens a link: a home of its own has no browser chosen, and
    (base / "bin").mkdir()                               # xdg-open would take any program of this machine that says it can
    (base / "bin/xdg-open").write_text(f'#!/bin/sh\nprintf "%s\\n" "$*" >> "{opened}"\n')
    (base / "bin/xdg-open").chmod(0o755)
    port, discover = free_port(), free_port(socket.SOCK_DGRAM)
    birch = None
    env_extra = {"PATH": f"{wl.TEST_BIN}:{base / 'bin'}:{os.environ.get('PATH', os.defpath)}", "HOME": str(home), "XDG_DATA_HOME": str(data), "ZORIA_FS_MOUNT": str(base / "fs"), "ZORIA_FILES_ROOT": str(base), "ZORIA_FILES_DRIVES": "",
                 "ZORIA_RAVEN_PORT": str(port), "ZORIA_RAVEN_DISCOVER": f"127.255.255.255:{discover}",
                 "QTWEBENGINE_CHROMIUM_FLAGS": '--disable-gpu --mute-audio --host-resolver-rules="MAP * ~NOTFOUND , EXCLUDE 127.0.0.1"'}
    try:
        with session("STANDARD", plugins_extra=("stipc",), extra={"config.ravenDir": str(base / "inbox"), "config.ravenName": "alder"}, env_extra=env_extra) as env:
            work = Path(env["ZORIA_WORK"])
            for d in ("dragnet", "trawl"):
                (work / "config" / d).mkdir(parents=True, exist_ok=True)
                (work / "config" / d / "settings.json").write_text(json.dumps({"lists": [], "search": site + "/found?q=%s", "archive": site}))

            def ipc(*a):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

            def until(want, seconds=10):
                end = time.time() + seconds
                while time.time() < end:
                    if want():
                        return True
                    time.sleep(0.15)
                return bool(want())

            def shot(tag):
                time.sleep(0.6)
                subprocess.run(["grim", str(SHOTS / f"programs-{tag}.png")], env=env)

            def key(name):                                  # as from a keyboard, through Wayfire
                for state in (True, False):
                    subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", "stipc/feed_key", json.dumps({"key": name, "state": state})], env=env, capture_output=True, timeout=10)

            def items():
                return [i[0] for i in json.loads(ipc("menu", "items") or "[]") if i]

            def choose(thing, label):
                """the menu of a thing, down to an entry with the arrow, Enter"""
                ipc("menu", "dismiss")
                time.sleep(0.4)
                ipc("menu", "things", thing)
                if not check(until(lambda: label in items()), f"{label} is offered for {Path(thing).name!r}: {items()}"):
                    return
                time.sleep(0.5)
                for _ in range(items().index(label) + 1):
                    key("KEY_DOWN")
                shot("menu-" + label.split()[0].strip("…").lower())
                key("KEY_ENTER")

            def running(name):                              # the session's own, by its runtime folder: never one of the user's
                out = []
                for p in Path("/proc").glob("[0-9]*"):
                    try:
                        if f"XDG_RUNTIME_DIR={env['XDG_RUNTIME_DIR']}".encode() in (p / "environ").read_bytes().split(b"\0"):
                            cmd = (p / "cmdline").read_bytes().split(b"\0")[:-1]
                            if cmd and cmd[0].endswith(name.encode()):
                                out.append((int(p.name), [c.decode(errors="replace") for c in cmd[1:]]))
                    except OSError:
                        pass
                return out

            def end(name):
                for pid, _ in running(name):
                    os.kill(pid, signal.SIGTERM)
                until(lambda: not running(name), 5)

            def queue():
                try:
                    return json.loads((Path(env["XDG_RUNTIME_DIR"]) / "siphon.json").read_text())["jobs"]
                except (OSError, ValueError, KeyError):
                    return []

            time.sleep(2)
            # ---- Download: SIPHON
            choose(f"{site}/plan.pdf?x=1&y=a%20b", "Download")
            got = lambda: [p for p in (home / "Downloads").rglob("*") if p.is_file() and p.read_bytes() == PLAN]  # noqa: E731
            check(until(got, 25), f"Download: the file is in the downloads folder, whole: {[p.name for p in (home / 'Downloads').rglob('*')]} {queue()}")
            check(until(lambda: [j["status"] for j in queue()] == ["done"]), f"SIPHON's queue says done: {queue()}")
            check("/plan.pdf?x=1&y=a%20b" in asked, f"the link was asked for as it is written: {asked}")
            shot("download")
            choose(f"{site}/gone.zip", "Download")
            check(until(lambda: "failed" in [j["status"] for j in queue()], 25), f"a link to nothing: it says that it failed: {[(j['status'], j.get('said')) for j in queue()]}")
            shot("download-gone")
            end("zoria-siphon")

            # ---- Send…: RAVEN, switched off at first
            gift = home / "umowa 'nowa' #2 100%.txt"
            gift.write_text("from this computer\n")
            raven = lambda: json.loads(ipc("raven", "state") or "{}")  # noqa: E731
            choose(str(gift), "Send…")
            check(until(lambda: raven().get("pending") == [str(gift)]), f"Send…: the file waits for a computer to be picked: {raven().get('pending')}")
            check(raven().get("on") is False and not raven().get("running"), "RAVEN is switched off and stays so: choosing Send… opens no port")
            shot("send-off")
            ipc("action", "setting", "config.ravenOn", "true")
            birch = Bird(base, "birch", free_port(), discover)
            check(until(lambda: [p["name"] for p in raven().get("peers", [])] == ["birch"], 25) and raven().get("pending") == [str(gift)], "switched on: the other computer shows up, the file still waits")
            shot("send-on")
            ipc("raven", "sendTo", "birch")
            check(until(lambda: raven().get("confirms")), f"the two have not met: the digits are compared first: {raven().get('confirms')}")
            for c in raven().get("confirms") or []:
                ipc("raven", "proceed", c["id"])
            offer = birch.until("offer")
            birch.cmd(cmd="accept", id=offer["id"])
            there = Path(birch.until("done")["paths"][0])
            check(there.name == gift.name and there.read_text() == "from this computer\n", f"and it arrives, whole and by its name: {there.name}")
            ipc("action", "setting", "config.ravenOn", "false")
            ipc("panel", "close", "raven")

            # ---- Show in folder: INDEX
            deep = home / "ąę dir #1"
            deep.mkdir()
            (deep / "50%20 off.txt").write_text("one\ntwo\n")
            (deep / "other.txt").write_text("x\n")
            (deep / "log:12").write_text("x\n")
            for tag, thing, want in (("name", deep / "50%20 off.txt", deep / "50%20 off.txt"), ("line", f"{deep}/50%20 off.txt:2", deep / "50%20 off.txt"),
                                     ("colon", deep / "log:12", deep / "log:12")):
                choose(str(thing), "Show in folder")
                check(until(lambda: running("zoria-files")) and running("zoria-files")[0][1] == ["--select", str(want)], f"Show in folder ({tag}): INDEX is told the file: {running('zoria-files')}")
                time.sleep(2)
                shot("folder-" + tag)
                end("zoria-files")
            # a place in a file from a script comes with its line: the file is what is shown
            subprocess.run([str(ROOT / "bin/zoriafs"), "styx", "--mount", str(base / "fs"), "--verb", "show", f"{deep}/50%20 off.txt:2"], env=env, timeout=10)
            check(until(lambda: running("zoria-files")) and running("zoria-files")[0][1] == ["--select", str(deep / "50%20 off.txt")], f"zoria styx --verb show FILE:LINE: {running('zoria-files')}")
            end("zoria-files")

            # ---- Search the web: TRAWL
            for text in ("rabbits & \"moons\" #2 100% + ąę", "two\nlines"):
                asked.clear()
                choose(text, "Search the web")
                q = lambda: [parse_qs(urlparse(p).query, keep_blank_values=True).get("q", [""])[0] for p in asked if p.startswith("/found")]  # noqa: E731
                check(until(lambda: q() == [" ".join(text.split())], 20), f"Search the web asks for the words as they are: {q()} {asked}")
                shot("search")
            check(len([a for _, a in running("zoria-dragnet") if not any(x.startswith("--type=") for x in a)]) == 1, "all in the one TRAWL")
            check(not opened.exists(), "nothing was opened with another program" + (": " + opened.read_text() if opened.exists() else ""))
            end("zoria-dragnet")
            log = [x for x in (work / "qs2.log").read_text(errors="replace").splitlines() if any(f in x for f in ("Things", "ZoriaFs", "Downloads.qml", "Raven", "ContextMenu")) and any(k in x for k in ("rror", "WARN", "loop"))]
            check(not log, "no QML warning" + "".join("\n      " + x for x in log[:6]))
    finally:
        if birch:
            birch.close()
        server.shutdown()
        tmp.cleanup()
    print("things-programs: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
