"""Settings as an application of its own (ROADMAP Open work 7.3; services/Settings.qml, app.qml, services/Panels.qml).

In a private Wayfire session: opening the settings starts a process of its own on the page asked for, and turning to
another page reaches it. A change made in the window is set by the shell (one writer of settings.json); a change made
in the shell shows in the window. Closing it ends the process, and no warning comes from either.

    python3 tests/test_settings_app.py
"""
import json
import re
import subprocess
import sys
import time
from pathlib import Path
from urllib.parse import quote

sys.path.insert(0, str(Path(__file__).resolve().parent))
from wsession import session  # noqa: E402
from shots import ROOT  # noqa: E402

SHOTS = ROOT / ".work/shots"


def main():
    failures = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what, flush=True)
        if not ok:
            failures.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("STANDARD") as env:
        def call(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

        def apps():
            """this session's Settings application: an app.qml process with REVISH_APP=cfg on this session's display"""
            out = []
            for pid in subprocess.run(["pgrep", "-f", "app.qml"], capture_output=True, text=True).stdout.split():
                try:
                    e = Path(f"/proc/{pid}/environ").read_bytes().split(b"\0")
                except OSError:
                    continue
                if b"REVISH_APP=cfg" in e and ("WAYLAND_DISPLAY=" + env.get("WAYLAND_DISPLAY", "")).encode() in e:
                    out.append(int(pid))
            return out

        def app(*a):
            pids = apps()
            if not pids:
                return ""
            return subprocess.run(["qs", "ipc", "--pid", str(pids[0]), "call", "app", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

        def wait(pred, secs=15):
            t0 = time.time()
            while time.time() - t0 < secs:
                if pred():
                    return True
                time.sleep(0.3)
            return pred()

        wait(lambda: call("panel", "page") != "" or call("lock", "state") != "", 20)
        time.sleep(2)
        check(not apps(), "no Settings process before it is opened")
        call("panel", "domain", "BAR")
        check(wait(lambda: len(apps()) == 1), "opening the settings starts one process of its own")
        check(wait(lambda: app("shown") == "BAR"), f"on the page asked for ({app('shown')!r})")
        check(wait(lambda: call("panel", "page") == "BAR"), "and the shell knows which page it shows")
        time.sleep(2)
        # one window, not two: the shell once also opened its own Settings panel beside the application (the user, 2026-12-16)
        from privatewl import wayfire_call
        def windows():
            return [v for v in wayfire_call(env, "window-rules/list-views") or [] if v.get("type") == "toplevel"]
        wins = windows()
        check(len(wins) == 1, f"one window for the settings ({len(wins)}: {[w.get('title') for w in wins]})")
        subprocess.run(["grim", str(SHOTS / "settings-app.png")], env=env)

        call("panel", "bring", "cfg")                   # what the menu entry runs (revish-settings.desktop)
        time.sleep(1.5)
        wins = windows()
        check(len(wins) == 1 and len(apps()) == 1, f"the menu entry brings the same window ({len(wins)} windows)")
        call("panel", "domain", "DOCK")
        check(wait(lambda: app("shown") == "DOCK") and len(apps()) == 1, "turning to another page reaches the same window")

        # the window -> the shell
        app("set", "config.barPosition", quote(json.dumps("top")))
        check(app("get", "config.barPosition") == '"top"', "a change in the window shows there at once")
        check(wait(lambda: call("action", "get", "config.barPosition") == '"top"'), "and the shell sets it")
        files = list(Path(env["XDG_STATE_HOME"]).rglob("settings.json"))
        text = files[0].read_text() if len(files) == 1 else ""
        check('"top"' in text, f"and writes settings.json ({len(files)} file, one writer)")
        # a burst of changes (a slider's drag) arrives as the last value
        for h in (30, 34, 38, 42):
            app("set", "config.barHeight", str(h))
        check(wait(lambda: call("action", "get", "config.barHeight") == "42"), "a burst of changes ends at the last value")
        time.sleep(1.5)
        check(app("get", "config.barHeight") == "42", "and the window does not jump back to an earlier one")

        # the shell -> the window (the desktop's edit mode, IPC, a preset's part)
        call("action", "setting", "config.barPosition", '"bottom"')
        check(wait(lambda: app("get", "config.barPosition") == '"bottom"'), "a change made in the shell shows in the window")
        call("action", "setting", "config.dockIconSize", "52")
        check(wait(lambda: app("get", "config.dockIconSize") == "52"), "and another")

        call("panel", "close", "cfg")
        check(wait(lambda: not apps(), 6), "closing the settings ends the process")
        call("panel", "toggle", "cfg")
        check(wait(lambda: len(apps()) == 1), "the toggle opens it again")
        call("panel", "toggle", "cfg")
        check(wait(lambda: not apps(), 6), "and closes it")

    log = (ROOT / ".work/shots/wsession.log").read_text(errors="replace")
    bad = [l for l in log.splitlines() if re.search(r"\b(WARN|ERROR)\b", l) and re.search(r"Settings(Panel)?\.qml|HostLook|app\.qml|Panels\.qml", l)
           and "SystemSettings.qml" not in l]
    check(not bad, "no warnings from the settings, the window or the hosting" + "".join("\n       " + l[:200] for l in bad[:6]))
    print("FAIL" if failures else "PASS")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
