"""SYSADMIN, a program of its own, in a whole private session: Super+, brings it up, brings it back from under another
window and puts it away; the shell's buttons open it on their views; Super+Esc stays the session screen; without the
program the panel inside the shell opens instead.

    python3 tests/sysadmin_desktop.py
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from wsession import ROOT, session  # noqa: E402

SHOTS = ROOT / ".work/shots"
failures = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures.append(what)


def wait(f, seconds=12):
    end = time.time() + seconds
    while time.time() < end:
        if f():
            return True
        time.sleep(0.2)
    return False


def main():
    subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "sysadmin"], check=True)
    SHOTS.mkdir(parents=True, exist_ok=True)
    own = {"SHELL": "/bin/sh"}                     # what is typed into its SHELL stays out of your shell's history
    with session("STANDARD", plugins_extra=("stipc",), ini_extra="[output:HEADLESS-1]\nmode = 1920x1080\n", env_extra=own) as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

        def wf(method, data=None):
            r = subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", method] + ([json.dumps(data)] if data is not None else []), env=env, capture_output=True, text=True)
            return json.loads(r.stdout or "null")

        def chord(key):
            for k, down in (("KEY_LEFTMETA", True), (key, True), (key, False), ("KEY_LEFTMETA", False)):
                wf("stipc/feed_key", {"key": k, "state": down})

        def state():
            out = subprocess.run([str(ROOT / "bin/zoria-sysadmin"), "--state"], env=env, capture_output=True, text=True, timeout=20).stdout
            return json.loads(out or "{}")

        def windows(app):
            return [v for v in wf("window-rules/list-views") or [] if v.get("type") == "toplevel" and v.get("app-id") == app and v.get("mapped")]

        def front():
            v = [v for v in wf("window-rules/list-views") or [] if v.get("type") == "toplevel" and v.get("activated")]
            return v[0]["app-id"] if v else ""

        check(wait(lambda: ipc("admin", "kind") == "program"), "the shell knows the program is there")
        check(state() == {}, "nothing of it runs before it is asked for")
        chord("KEY_COMMA")
        check(wait(lambda: windows("zoria-sysadmin") and front() == "zoria-sysadmin", 20), "Super+, opens it, in front")
        check(ipc("action", "iconOf", "zoria-sysadmin").endswith("/zoria-sysadmin.svg"), "with its own picture")
        time.sleep(2)
        subprocess.run(["grim", str(SHOTS / "sysadmin-desktop.png")], env=env)
        subprocess.Popen(["foot", "-T", "cover"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        check(wait(lambda: front() == "foot"), "another window comes over it")
        chord("KEY_COMMA")
        check(wait(lambda: front() == "zoria-sysadmin") and state().get("visible"), "Super+, brings it back up, not away")
        chord("KEY_COMMA")
        check(wait(lambda: state().get("visible") is False), "in front, Super+, puts it away; it goes on")
        ipc("admin", "open", "units")
        check(wait(lambda: state().get("view") == "service" and state().get("visible")), "a button that leads to the services opens them there")
        ipc("admin", "open", "map")
        check(wait(lambda: state().get("view") == "map"), "and one that leads to the map of the network the map")
        ipc("admin", "close")
        check(wait(lambda: state().get("visible") is False), "the shell can put it away")
        before = state()
        chord("KEY_ESC")
        time.sleep(1.5)
        check(state() == before, "Super+Esc is still the session screen, not this")
        chord("KEY_ESC")
        subprocess.run([str(ROOT / "bin/zoria-sysadmin"), "--quit"], env=env)
        check(wait(lambda: state() == {}), "ended, nothing of it is left")
    with session("STANDARD", env_extra=own) as env:
        # nobody asked for it before: the first click on the processor in the bar opened the panel inside the shell
        ipc_of(env, "action", "run", "ui:admin")
        check(wait(lambda: json.loads(subprocess.run([str(ROOT / "bin/zoria-sysadmin"), "--state"], env=env, capture_output=True, text=True, timeout=20).stdout or "{}").get("visible"), 20),
              "the first way in after the start opens the program")
        subprocess.run([str(ROOT / "bin/zoria-sysadmin"), "--quit"], env=env)
    with session("STANDARD", env_extra=own | {"ZORIA_ADMIN_PANEL": "1"}) as env:
        check(ipc_of(env, "admin", "kind") == "panel", "without the program the shell has its own panel")
        ipc_of(env, "action", "run", "ui:admin")
        check(wait(lambda: json.loads(ipc_of(env, "admin", "state") or "{}").get("category") == "overview"), "and that is what opens")
        ipc_of(env, "admin", "open", "map")
        check(wait(lambda: json.loads(ipc_of(env, "admin", "state") or "{}").get("view") == "map"), "on the view asked for")
    print("FAILED: " + "; ".join(failures) if failures else "all good")
    return 1 if failures else 0


def ipc_of(env, *a):
    return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()


if __name__ == "__main__":
    sys.exit(main())
