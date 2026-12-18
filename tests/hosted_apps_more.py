"""HOURGLASS, SIPHON, SONAR and RAVEN as applications of their own (ROADMAP Open work 7.4; services/HostedMirror.qml) in a
private labwc session. Their work stays in the shell (the countdowns, the download queue, SONAR's readings, RAVEN's
engine): each application shows the shell's state and sends its clicks there, so nothing runs twice and the bar's chips
go on counting.

    python3 tests/hosted_apps_more.py
"""
import json
import re
import socket
import subprocess
import sys
import time
import urllib.parse
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402

SHOTS = ROOT / ".work/shots"
failures = []
KNOWN = re.compile(r"Could not load icon|variable-width|qt\.qpa\.services|Failed to register with host portal|background effect|Quickshell was built against Qt|pipewire|PulseAudio"
                   r"|bin/zoria-workspaces")      # every application and the shell: not built in this checkout


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures.append(what)


def free_port(kind=socket.SOCK_STREAM):
    with socket.socket(socket.AF_INET, kind) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def main():
    subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "raven"], check=True)
    SHOTS.mkdir(parents=True, exist_ok=True)
    port, discover = free_port(), free_port(socket.SOCK_DGRAM)
    with session("standard", env_extra={"ZORIA_RAVEN_PORT": str(port), "ZORIA_RAVEN_DISCOVER": f"127.255.255.255:{discover}"}) as env:
        work = Path(env["ZORIA_WORK"])
        shell = int((work / "qs.pid").read_text())

        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

        def apps():
            out = subprocess.run(["pgrep", "-P", str(shell), "-f", "app.qml"], capture_output=True, text=True).stdout.split()
            return [int(p) for p in out]

        def children(pid, pattern):
            return subprocess.run(["pgrep", "-P", str(pid), "-f", pattern], capture_output=True, text=True).stdout.split()

        def app_call(pid, *a):
            return subprocess.run(["qs", "ipc", "--pid", str(pid), "call", "app", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

        def held(pid):
            try:
                return json.loads(app_call(pid, "held") or "{}")
            except ValueError:
                return {}

        def act(pid, fn, *args):
            return app_call(pid, "act", fn, urllib.parse.quote(json.dumps(list(args)), safe=""))

        def wait(pred, secs=12):
            t0 = time.time()
            while time.time() - t0 < secs:
                if pred():
                    return True
                time.sleep(0.3)
            return pred()

        def open_app(key):
            ipc("panel", "open", key)
            up = wait(lambda: len(apps()) == 1)
            pid = apps()[0] if apps() else 0
            check(up and wait(lambda: app_call(pid, "key") == key), f"{key}: opening it starts one process of its own")
            wait(lambda: held(pid) != {})                              # it has read the shell's state once
            return pid

        def close_app(key, pid):
            time.sleep(1)
            subprocess.run(["grim", str(SHOTS / f"hosted-{key}.png")], env=env, check=True)
            log = subprocess.run(["qs", "log", "--pid", str(pid)], env=env, capture_output=True, text=True, timeout=20).stdout
            warns = [line.strip() for line in log.splitlines() if re.search(r"\b(WARN|ERROR)\b", line) and not KNOWN.search(line)]
            check(not warns, f"{key}: the application warns of nothing ({warns[:3]})")
            ipc("panel", "close", key)
            check(wait(lambda: not apps(), 5), f"{key}: closed, the process is gone")

        # ---------------------------------------------------------------- HOURGLASS
        ipc("timer", "start", "25m")                                   # before it opens: the shell's countdown
        pid = open_app("timer")
        check(wait(lambda: len(held(pid).get("timers", [])) == 1), "HOURGLASS shows the countdown the shell runs")
        act(pid, "addText", "10m", "TEA")
        check(wait(lambda: [t["label"] for t in held(pid).get("timers", [])] == ["25:00", "TEA"]), "a countdown added in the application runs in the shell and comes back")
        act(pid, "swToggle")
        check(wait(lambda: held(pid).get("swRunning") is True), "the stopwatch starts in the shell")
        close_app("timer", pid)
        inspect = ipc("action", "inspect")
        check(inspect != "", "the shell answers after HOURGLASS closed")
        pid = open_app("timer")
        check(wait(lambda: len(held(pid).get("timers", [])) == 2 and held(pid).get("swRunning") is True), "closed and opened again: the countdowns went on in the shell")
        act(pid, "swReset")
        check(wait(lambda: held(pid).get("swRunning") is False), "and the stopwatch resets")
        close_app("timer", pid)

        # ---------------------------------------------------------------- SIPHON
        ipc("download", "prepare", "https://example.invalid/file.iso")      # INDEX's handoff: the form is filled, nothing queued
        check(wait(lambda: len(apps()) == 1), "SIPHON: a handed link opens it")
        pid = apps()[0] if apps() else 0
        check(wait(lambda: app_call(pid, "key") == "dl"), "and that process is SIPHON")
        check(wait(lambda: held(pid).get("pendingUrl", "x") == ""), "the panel took the link (and told the shell)")
        act(pid, "add", "http://127.0.0.1:9/nothing.iso", "file")      # nowhere: it fails at once, nothing leaves the machine
        check(wait(lambda: [j["status"] for j in held(pid).get("jobs", [])] == ["failed"], 15), "a link added in the application is fetched by the shell (and fails there)")
        shell_jobs = json.loads(ipc("download", "list") or "[]")
        check(len(shell_jobs) == 1 and shell_jobs[0]["status"] == "failed", "the shell's queue is the one the application shows")
        check(not children(pid, "curl|aria2c|yt-dlp"), "the application runs no downloader")
        act(pid, "clearFinished")
        check(wait(lambda: held(pid).get("jobs") == []), "CLEAR FINISHED goes to the shell")
        close_app("dl", pid)

        # ---------------------------------------------------------------- SONAR
        pid = open_app("net")
        check(wait(lambda: held(pid).get("ready") is True, 15), "SONAR shows the shell's readings")
        check(len(children(shell, "sonar watch")) == 1 and not children(pid, "sonar"), "only the shell reads (one helper, none in the application)")
        act(pid, "stage", "203.0.113.7", "test", False)
        check(wait(lambda: json.loads(ipc("action", "sonarState") or "{}").get("staged") == ["203.0.113.7"]), "a host staged in the application is staged in the shell")
        act(pid, "revert")
        check(wait(lambda: held(pid).get("staged") == []), "and REVERT takes it back")
        close_app("net", pid)

        # ---------------------------------------------------------------- RAVEN
        ipc("action", "setting", "config.ravenOn", "true")
        check(wait(lambda: json.loads(ipc("raven", "state") or "{}").get("running") is True, 20), "RAVEN's engine runs in the shell")
        ipc("raven", "add", "/etc/os-release")                        # picked before the application is there
        pid = open_app("raven")
        check(wait(lambda: held(pid).get("running") is True and (held(pid).get("me") or {}).get("port") == port), "the application shows the shell's engine")
        time.sleep(2)
        check(json.loads(ipc("raven", "state") or "{}").get("pending") == ["/etc/os-release"] and held(pid).get("pending") == ["/etc/os-release"],
              "what waited in the shell is still there once the application has started (it sends nothing of its own start)")
        act(pid, "clearPending")
        check(wait(lambda: json.loads(ipc("raven", "state") or "{}").get("pending") == []), "CANCEL in the application clears it in the shell")
        act(pid, "add", "/etc/hostname")
        check(wait(lambda: json.loads(ipc("raven", "state") or "{}").get("pending") == ["/etc/hostname"]), "a file picked in the application waits in the shell")
        act(pid, "clearPending")
        check(wait(lambda: json.loads(ipc("raven", "state") or "{}").get("pending") == []), "CANCEL clears it there")
        engines = subprocess.run(["pgrep", "-f", f"zoria-raven serve.*--port {port}"], capture_output=True, text=True).stdout.split()
        check(len(engines) == 1 and not children(pid, "zoria-raven"), f"one engine, the shell's ({len(engines)})")
        close_app("raven", pid)
        check(json.loads(ipc("raven", "state") or "{}").get("running") is True, "closing RAVEN leaves the engine listening")
        ipc("action", "setting", "config.ravenOn", "false")
        time.sleep(1)
    print("hosted apps (more): all good" if not failures else f"hosted apps (more): {len(failures)} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
