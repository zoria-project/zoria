#!/usr/bin/env python3
"""The message bus is started afresh under a running shell, in a private Wayfire session: a locked shell stays where it is
until the password is typed, and then the shell quits by itself, for scripts/session.sh to start it again (its players,
notifications and tray would stay on the dead bus: ROADMAP 242). No PAM (see tests/lock_session.py).

    python3 tests/bus_return.py
"""
import json
import os
import re
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402
from wsession import session  # noqa: E402

fails = []


def check(ok, what):
    print(("ok   " if ok else "FAIL ") + what, flush=True)
    if not ok:
        fails.append(what)


def wait(cond, seconds=15):
    t0 = time.time()
    while time.time() - t0 < seconds:
        if cond():
            return True
        time.sleep(0.25)
    return False


def alive(pid):
    try:
        return Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()[0] != "Z"
    except OSError:
        return False


with session("GHOST", env_extra={"ZORIA_SUPERVISED": "1", "ZORIA_TEST_LOCK_PASSWORD": "test-lock-pass"}) as env:
    def call(*a):
        return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

    shell = int((Path(env["ZORIA_WORK"]) / "qs.pid").read_text())
    path = re.search(r"unix:path=([^,]+)", env["DBUS_SESSION_BUS_ADDRESS"])[1]
    mine = subprocess.run(["pgrep", "-P", str(os.getpid()), "-x", "dbus-daemon"], capture_output=True, text=True).stdout.split()
    check(len(mine) == 1, "the session has a bus of its own")

    def watchers():
        return subprocess.run(["pgrep", "-P", str(shell), "-f", "zoria-helper bus-watch"], capture_output=True, text=True).stdout.split()

    check(wait(lambda: len(watchers()) == 1), "a shell the session starts again has one watcher of the bus")
    watcher = int(watchers()[0])
    subprocess.run(["wtype", "-k", "Escape"], env=env, timeout=10)              # the session has no keyboard before its first key
    call("lock", "now")
    check(wait(lambda: json.loads(call("lock", "state") or "{}").get("secure")), "the screen is locked")
    subprocess.run(["kill", mine[0]], check=True)
    time.sleep(2)
    check(alive(shell), "the bus is gone and the shell waits for another one")
    Path(path).unlink(missing_ok=True)
    bus = subprocess.Popen(["dbus-daemon", "--config-file", str(ROOT / "tests/dbus-quiet.conf"), "--nofork", f"--address=unix:path={path}"])
    try:
        time.sleep(4)
        check(alive(shell) and json.loads(call("lock", "state") or "{}").get("locked"), "a new bus does not take the lock down")
        subprocess.run(["wtype", "test-lock-pass"], env=env, timeout=10)
        time.sleep(0.3)
        subprocess.run(["wtype", "-k", "Return"], env=env, timeout=10)
        check(wait(lambda: not alive(shell)), "unlocked, the shell quits to be started again")
        check(wait(lambda: not alive(watcher), 5), "and its watcher goes with it")
    finally:
        bus.terminate()
print("FAIL" if fails else "PASS")
sys.exit(1 if fails else 0)
