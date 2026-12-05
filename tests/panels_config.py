"""Settings → Apps → Panels (ROADMAP 24; services/Panels.qml, modules/settings/PanelsPage.qml) in a private labwc session:
a panel switched off leaves the menus and cannot be opened; the order is yours; a hosted panel in the tray stays running
when closed and comes back as the same process; all of it is still there after the shell reloads.

    python3 tests/panels_config.py
"""
import json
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

        def panels():
            try:
                return json.loads(ipc("panel", "list") or "{}")
            except ValueError:
                return {}

        def is_open(name):
            try:
                return json.loads(ipc("panel", "state", name) or "{}").get("open")
            except ValueError:
                return None

        def apps():
            return [int(p) for p in subprocess.run(["pgrep", "-P", str(shell), "-f", "app.qml"], capture_output=True, text=True).stdout.split()]

        def wait(pred, secs=10):
            t0 = time.time()
            while time.time() - t0 < secs:
                if pred():
                    return True
                time.sleep(0.3)
            return pred()

        first = panels().get("shown", [])
        check("timer" in first and "cfg" in first and first[0] == "windows", f"every panel is offered, in the built-in order ({len(first)})")

        ipc("panel", "off", "timer", "true")
        ipc("panel", "off", "cfg", "true")
        time.sleep(0.6)
        p = panels()
        check("timer" not in p.get("shown", []) and "cfg" in p.get("shown", []), f"HOURGLASS switched off leaves the menus; SETTINGS cannot be switched off ({p})")
        ipc("panel", "open", "timer")
        time.sleep(0.8)
        check(is_open("timer") is False, "and a panel that is off does not open")

        for _ in range(20):
            ipc("panel", "move", "cfg", "-1")                     # to the top, a step at a time as the page's arrow does
        for _ in range(3):
            ipc("panel", "move", "notes", "-1")
        time.sleep(0.6)
        mine = panels().get("shown", [])
        check(mine[0] == "cfg" and mine.index("notes") < mine.index("web") and sorted(mine + ["timer"]) == sorted(first), f"the order is yours ({mine[:5]})")

        ipc("panel", "domain", "PANELS")
        time.sleep(2.5)
        subprocess.run(["grim", str(SHOTS / "panels-page.png")], env=env, check=True)
        check(ipc("panel", "page") == "PANELS", "Settings → Apps → Panels is a page")
        ipc("panel", "close", "cfg")

        # the tray: SCRIBE stays running when closed
        ipc("panel", "tray", "notes", "true")
        time.sleep(0.5)
        ipc("panel", "open", "notes")
        check(wait(lambda: len(apps()) == 1) and is_open("notes"), "SCRIBE opens (a process of its own)")
        pid = apps()[0] if apps() else 0
        time.sleep(2)
        ipc("panel", "close", "notes")
        time.sleep(4)                                            # longer than the shell waits before it would stop one
        check(apps() == [pid] and is_open("notes") is False and "notes" in panels().get("background", []), "closed, it stays in the tray: the same process, unseen")
        ipc("panel", "open", "notes")
        time.sleep(1.5)
        check(apps() == [pid] and is_open("notes") and "notes" not in panels().get("background", []), "opened again it is the same process")
        ipc("panel", "quit", "notes")
        check(wait(lambda: not apps(), 6), "quit ends it, tray or not")

        ipc("action", "run", "reload")
        time.sleep(5)
        wait(lambda: "shown" in panels(), 30)
        p = panels()
        check(p.get("shown") == mine and p.get("off") == ["timer"] and p.get("tray") == ["notes"], "after a reload of the shell it is all as it was left")
    print("panels: all good" if not failures else f"panels: {len(failures)} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
