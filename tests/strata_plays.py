#!/usr/bin/env python3
"""STRATA keeps every play of the day as it happens (ROADMAP 47), in a private labwc session.

    python3 tests/strata_plays.py

A stub player plays one song whose title and id never change. Started over without a word it is a second play, a few
seconds of it a third (short plays are kept), each with its own times and in order; with music logging switched off
a further play is not written; and the day read back from its file shows the same list.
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
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def plays():
            ipc("strata", "sample")
            try:
                s = json.loads(ipc("strata", "state") or "{}")
            except ValueError:
                s = {}
            return s.get("view", {}).get("music", []), s

        def restart():
            subprocess.run(["gdbus", "call", "--session", "--dest", "org.mpris.MediaPlayer2.clockstub", "--object-path", "/org/mpris/MediaPlayer2",
                            "--method", "org.revish.Test.Jump", "0.0", "false"], env=env, capture_output=True, text=True)

        def until(n, seconds=14):
            end = time.time() + seconds
            m, s = plays()
            while len(m) < n and time.time() < end:
                time.sleep(1.0)
                m, s = plays()
            return m, s

        time.sleep(5)
        ipc("action", "setting", "config.journal", "true")
        ipc("action", "setting", "config.journalMusic", "true")
        check(plays()[0] == [], "nothing played yet today")
        stub = subprocess.Popen([sys.executable, str(ROOT / "tests/mpris_clock_stub.py")], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        m, s = until(1, 25)
        check(len(m) == 1 and m[0].get("t") == "Stub — Same song" and m[0].get("artist") == "Stub" and m[0].get("track") == "Same song",
              f"the song is written with its artist and title ({m})")
        time.sleep(9)                                         # far enough in for a start-over to be one
        restart()
        m, s = until(2)
        check(len(m) == 2 and m[1].get("t") == m[0].get("t"), f"started over without a word: a second play of the same song ({len(m)})")
        time.sleep(7)
        restart()
        m, s = until(3)
        check(len(m) == 3, f"and a third ({len(m)})")
        check(all(m[i]["s"] <= m[i]["e"] and (i == 0 or m[i - 1]["s"] <= m[i]["s"]) for i in range(len(m))), f"in order, each with its own times ({[(p['s'], p['e']) for p in m]})")
        check(len(m) >= 2 and m[1]["e"] - m[1]["s"] < 25, f"the short play in the middle is kept ({m[1]['e'] - m[1]['s'] if len(m) > 1 else '-'} s)")
        ipc("action", "setting", "config.journalMusic", "false")
        time.sleep(7)
        restart()
        time.sleep(8)
        m2, s = plays()
        check(len(m2) == len(m), f"music logging off: the next play is not written ({len(m)} -> {len(m2)})")
        day = Path(env["XDG_STATE_HOME"]) / "revish/strata" / f"{s.get('today')}.json"
        kept = json.loads(day.read_text()).get("music", []) if day.exists() else None
        check(kept is not None and [p["t"] for p in kept] == [p["t"] for p in m2], f"the day's file holds the same list ({None if kept is None else len(kept)} plays in {day.name})")
        ipc("strata", "showDay", "2001-01-01")
        time.sleep(1.0)
        ipc("strata", "showDay", s.get("today", ""))
        time.sleep(1.5)
        try:
            again = json.loads(ipc("strata", "state")).get("view", {}).get("music", [])
        except ValueError:
            again = None
        check(again is not None and len(again) == len(m2), f"and the day shown again brings it back ({None if again is None else len(again)})")
        stub.terminate()
    print("strata plays: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
