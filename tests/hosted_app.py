"""A hosted application (services/Panels.qml, app.qml; ROADMAP 22) in a private labwc session: SCRIBE runs as a process of
its own. Opening it starts that process and the shell builds no panel for it; killing it (a crash) leaves the shell up and
the panel closed, and it opens again; the shell closing it asks it to finish, and it is gone with all of its memory.

    python3 tests/hosted_app.py
"""
import json
import os
import signal
import subprocess
import sys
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


def main():
    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("standard") as env:
        work = Path(env["REVISH_WORK"])
        shell = int((work / "qs.pid").read_text())

        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

        def is_open():
            try:
                return json.loads(ipc("panel", "state", "notes") or "{}").get("open")
            except ValueError:
                return None

        def apps():          # this session's own: children of its shell
            out = subprocess.run(["pgrep", "-P", str(shell), "-f", "app.qml"], capture_output=True, text=True).stdout.split()
            return [int(p) for p in out]

        def wait(pred, secs=12):
            t0 = time.time()
            while time.time() - t0 < secs:
                if pred():
                    return True
                time.sleep(0.3)
            return pred()

        check(not apps() and not is_open(), "nothing runs before SCRIBE is opened")
        ipc("panel", "open", "notes")
        check(wait(lambda: len(apps()) == 1) and is_open(), "opening SCRIBE starts one process of its own")
        time.sleep(3)
        subprocess.run(["grim", str(SHOTS / "hosted-scribe.png")], env=env, check=True)
        first = apps()[0] if apps() else 0
        key = subprocess.run(["qs", "ipc", "--pid", str(first), "call", "app", "key"], env=env, capture_output=True, text=True, timeout=20).stdout.strip()
        check(key == "notes", f"and that process is SCRIBE ({key!r})")

        # it wears the shell's look, and follows a change of it (services/HostLook.qml)
        files = list(Path(env["XDG_STATE_HOME"]).rglob("look.json"))
        text = files[0].read_text() if files else ""
        check(len(files) == 1 and '"barPosition":"bottom"' in text and '"theme":{' in text, f"the shell wrote down its look for it (STANDARD: the bar at the bottom; {len(files)} file)")
        before = (SHOTS / "hosted-scribe.png").read_bytes()
        ipc("action", "preset", "GHOST")
        time.sleep(6)
        subprocess.run(["grim", str(SHOTS / "hosted-scribe-ghost.png")], env=env, check=True)
        check(wait(lambda: len(apps()) == 1) and is_open(), "after a preset switch (the shell reloads) SCRIBE is open again")
        first = apps()[0] if apps() else 0

        os.kill(first, signal.SIGKILL)                       # a crash
        check(wait(lambda: not apps() and is_open() is False), "killed: the panel is closed")
        check(os.path.exists(f"/proc/{shell}") and ipc("lock", "state") != "", "and the shell is still up and answering")

        ipc("panel", "open", "notes")
        check(wait(lambda: len(apps()) == 1) and apps()[0] != first, "it opens again, a new process")
        time.sleep(2)
        ipc("panel", "close", "notes")
        check(wait(lambda: not apps(), 2.5), "closed by the shell: it finishes by itself, before the shell would stop it")
        check(is_open() is False, "and the panel is closed")
        ipc("panel", "toggle", "notes")
        check(wait(lambda: len(apps()) == 1), "the toggle opens it")
        ipc("panel", "toggle", "notes")
        check(wait(lambda: not apps()), "and closes it")
        time.sleep(1)

        # the others that hold nothing for the shell: TAPEDECK, STRATA (it reads the day the shell records), ALMANAC
        def pss(pid):
            try:
                return sum(int(line.split()[1]) for line in open(f"/proc/{pid}/smaps_rollup") if line.startswith("Pss:")) // 1024
            except OSError:
                return -1

        for name in ("media", "strata", "sched"):
            ipc("panel", "open", name)
            up = wait(lambda: len(apps()) == 1)
            pid = apps()[0] if apps() else 0

            def app_key():          # the process is there before its IPC is: under load that takes a moment
                return subprocess.run(["qs", "ipc", "--pid", str(pid), "call", "app", "key"], env=env, capture_output=True, text=True, timeout=20).stdout.strip()
            wait(lambda: app_key() == name)
            key = app_key()
            time.sleep(3)
            subprocess.run(["grim", str(SHOTS / f"hosted-{name}.png")], env=env, check=True)
            size = pss(pid)
            ipc("panel", "close", name)
            check(up and key == name and wait(lambda: not apps(), 4), f"{name}: a process of its own ({size} MB here), gone when closed")
        strata = list((Path(env["XDG_STATE_HOME"]) / "revish/strata").glob("*.json"))
        check(len(strata) <= 1, f"and only the shell wrote the day's record ({len(strata)} file)")

        # the shell itself dies with an application open: the application goes too (the next shell starts its own)
        ipc("panel", "open", "notes")
        wait(lambda: len(apps()) == 1)
        orphan = apps()[0] if apps() else 0
        time.sleep(2)
        os.kill(shell, signal.SIGKILL)
        try:
            os.waitpid(shell, 0)                 # as the session's supervisor does: a zombie would still count as alive
        except ChildProcessError:
            pass
        gone = False
        t0 = time.time()
        while time.time() - t0 < 8 and not gone:
            gone = not os.path.exists(f"/proc/{orphan}")
            time.sleep(0.2)
        check(orphan and gone, "the shell killed: its application does not outlive it")
    print("hosted app: all good" if not failures else f"hosted app: {len(failures)} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
