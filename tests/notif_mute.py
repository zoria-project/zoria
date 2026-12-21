#!/usr/bin/env python3
"""Muting one application's notices (services/Notifs.qml), in a private labwc session (tests/lsession.py): a muted
application's notice never pops up but is kept in the notification centre; a critical one from it still pops up; the
others pop up as before; unmuting brings its popups back; the list is the setting notifMuted.

    python3 tests/notif_mute.py
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    with session("STANDARD") as env:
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

    print("PASS" if not fails else f"FAIL ({len(fails)})")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
