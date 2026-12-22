#!/usr/bin/env python3
"""Muting one application's notices (services/Notifs.qml), in a private Wayfire session: a muted
application's notice never pops up but is kept in the notification centre; a critical one from it still pops up; the
others pop up as before; unmuting brings its popups back; the list is the setting notifMuted. A right click closes one
notice, and leaves no error in the log (it was closed twice until 2026-12-22).

    python3 tests/notif_mute.py
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from wsession import ROOT, session  # noqa: E402


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    with session("STANDARD", plugins_extra=("stipc",)) as env:
        time.sleep(5)

        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "notifs", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def send(app, summary, *extra):
            subprocess.run(["notify-send", "-a", app, *extra, summary, "body"], env=env, timeout=30)
            time.sleep(1)

        check(json.loads(ipc("muted") or "null") == [], "nothing is muted at first")
        ipc("mute", "Noisy")
        check(json.loads(ipc("muted")) == ["noisy"], "mute keeps the app's key, lower case: " + ipc("muted"))
        send("Noisy", "spam one")
        send("Quiet", "a real notice")
        pops = json.loads(ipc("popups"))
        check("noisy" not in pops, "a muted app's notice does not pop up: " + str(pops))
        check("quiet" in pops, "another app's notice still pops up: " + str(pops))
        check("noisy" in json.loads(ipc("apps")), "the muted notice is kept in the centre")
        send("Noisy", "on fire", "-u", "critical")
        check("noisy" in json.loads(ipc("popups")), "a critical notice of a muted app still pops up")
        # the centre with the bell in each group's header: it loads with no QML error from NotificationGroup
        subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "control", "toggle"], env=env, capture_output=True, timeout=30)
        time.sleep(2)
        log = (Path(env["ZORIA_WORK"]) / "qs2.log").read_text(errors="replace")
        bad = [ln for ln in log.splitlines() if "NotificationGroup.qml" in ln]
        check(not bad, "the notification centre shows the groups with no error" + ("".join("\n      " + ln for ln in bad[:4])))
        subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "control", "toggle"], env=env, capture_output=True, timeout=30)
        ipc("unmute", "Noisy")
        check(json.loads(ipc("muted")) == [], "unmute takes it off the list")
        send("Noisy", "spam two")
        check(json.loads(ipc("popups")).count("noisy") >= 1, "after unmuting its notices pop up again")
        ipc("clear")
        time.sleep(1)
        send("Closed", "by a right click", "-t", "20000")
        for x, y in ((1060, 602), (1060, 580)):                    # the notice stands over the bar on the right (STANDARD)
            for method, data in (("stipc/move_cursor", {"x": x, "y": y}), ("stipc/feed_button", {"combo": "BTN_RIGHT", "mode": "press"}),
                                 ("stipc/feed_button", {"combo": "BTN_RIGHT", "mode": "release"})):
                subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", method, json.dumps(data)], env=env, capture_output=True, timeout=10)
                time.sleep(0.15)
            time.sleep(0.6)
            if "closed" not in json.loads(ipc("apps")):
                break
        check("closed" not in json.loads(ipc("apps")), "a right click closes a notice")
        send("Kept", "over a reload", "-t", "20000")
        subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", "run", "reload"], env=env, capture_output=True, timeout=30)
        t0 = time.time()
        while time.time() - t0 < 30 and "kept" not in (ipc("apps") if time.time() - t0 > 3 else ""):
            time.sleep(0.3)
        check("kept" in ipc("apps"), "a reload of the shell keeps a notice")
        ipc("dismiss", "Kept")
        time.sleep(0.5)
        check(ipc("apps") == "[]", "and it can be closed after that: " + ipc("apps"))
        time.sleep(0.5)
        log = "".join(p.read_text(errors="replace") for p in Path(env["ZORIA_WORK"]).glob("qs*.log"))
        check("destroyed notification" not in log, "and it is closed once, with no error in the log")

    print("PASS" if not fails else f"FAIL ({len(fails)})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
