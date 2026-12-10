#!/usr/bin/env python3
"""Looking through what played in STRATA (ROADMAP 89), in a private labwc session; nothing reaches your desktop.

    python3 tests/strata_look.py

A day with nine plays in three hours is put in place, STRATA is opened and its list is asked for in each of its three
ways and with words to find by; then the list is put up in the panel and a picture is taken (tests/out/strata-look.png).
"""
import datetime
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402

SHOTS = ROOT / "tests/out"


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("STANDARD") as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def panel(*a):
            """STRATA runs as a process of its own (a hosted panel): the call goes to that one"""
            mine = ("XDG_RUNTIME_DIR=" + env["XDG_RUNTIME_DIR"]).encode()
            for d in Path("/proc").iterdir():
                try:
                    if d.name.isdigit():
                        e = (d / "environ").read_bytes().split(b"\0")
                        if b"REVISH_APP=strata" in e and mine in e:
                            return subprocess.run(["qs", "ipc", "--pid", d.name, "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()
                except OSError:
                    pass
            return ""

        time.sleep(4)
        ipc("action", "setting", "config.journalMusic", "true")
        today = datetime.date.today().isoformat()
        kept = Path(env["XDG_STATE_HOME"]) / "revish/strata"
        kept.mkdir(parents=True, exist_ok=True)
        H = 3600
        plays = [("Night Owls — Blue Hour", 9 * H + 120, 9 * H + 420), ("Night Owls — Blue Hour", 9 * H + 420, 9 * H + 460), ("Night Owls — Slow Train", 9 * H + 500, 9 * H + 800),
                 ("The Players — Song number 2", 10 * H + 60, 10 * H + 300), ("Night Owls — Blue Hour", 10 * H + 300, 10 * H + 600), ("The Players — Song number 3", 10 * H + 700, 10 * H + 900),
                 ("Solo Hands — Étude", 11 * H + 10, 11 * H + 250), ("The Players — Song number 2", 11 * H + 300, 11 * H + 540), ("Night Owls — Slow Train", 11 * H + 600, 11 * H + 900)]
        (kept / f"{today}.json").write_text(json.dumps({"date": today, "apps": [], "notes": [], "music": [{"t": t, "s": s, "e": e} for t, s, e in plays]}))
        ipc("strata", "open")
        end = time.time() + 20
        rows = []
        while time.time() < end and not rows:
            time.sleep(1.0)
            try:
                rows = json.loads(panel("app", "plays", "order", "") or "[]")
            except ValueError:
                rows = []
        kinds = [r["kind"] for r in rows]
        check(kinds.count("play") == 9 and [r["label"] for r in rows if r["kind"] == "hour"] == ["09:00", "10:00", "11:00"], f"in order: nine plays under their three hours ({kinds})")
        only = [r for r in rows if r["kind"] == "play"]
        check(only and only[0]["track"] == "Blue Hour" and only[0]["artist"] == "Night Owls" and only[0]["secs"] == 300 and not only[0]["again"] and only[1]["again"],
              "each with its song, artist and time, and the same song straight after marked as played again")
        songs = json.loads(panel("app", "plays", "song", "") or "[]")
        check([(r["track"], r["n"]) for r in songs][:2] == [("Blue Hour", 3), ("Slow Train", 2)] and len(songs) == 5 and songs[0]["secs"] == 640,
              f"by song: each once, the most played first, with its count and time ({[(r['track'], r['n']) for r in songs]})")
        artists = json.loads(panel("app", "plays", "artist", "") or "[]")
        check([(r["track"], r["n"], r["artist"]) for r in artists] == [("Night Owls", 5, "2 songs"), ("The Players", 3, "2 songs"), ("Solo Hands", 1, "1 song")],
              f"by artist: the same, one row an artist ({[(r['track'], r['n']) for r in artists]})")
        found = json.loads(panel("app", "plays", "order", "PLAYERS") or "[]")
        check(sum(r["kind"] == "play" for r in found) == 3 and all(r["artist"] == "The Players" for r in found if r["kind"] == "play"), "words to find by narrow it, whatever their case")
        check(json.loads(panel("app", "plays", "song", "nothing like it") or "[1]") == [], "and words nothing answers to leave it empty")
        panel("app", "plays", "order", "")
        time.sleep(2.0)
        subprocess.run(["grim", str(SHOTS / "strata-look.png")], env=env, check=True)
        panel("app", "plays", "song", "")
        time.sleep(1.5)
        subprocess.run(["grim", str(SHOTS / "strata-look-song.png")], env=env, check=True)
        log = "".join(p.read_text(errors="replace") for p in Path(env["REVISH_WORK"]).glob("*.log"))
        check("StrataPlays.qml" not in log, "no script error from the list")
    print("strata look: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
