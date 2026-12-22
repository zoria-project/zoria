"""STRATA, a program of its own, in a whole private session: opened from the shell and on a day, it knows what the shell
keeps and the calendars' events, forgets through the shell, and what is ticked in one is ticked in the other.

    python3 tests/strata_desktop.py
"""
import datetime
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402

SHOTS = ROOT / ".work/shots"
H = 3600
failures = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures.append(what)


def wait(f, seconds=10):
    end = time.time() + seconds
    while time.time() < end:
        if f():
            return True
        time.sleep(0.2)
    return False


def main():
    subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "strata"], check=True)
    SHOTS.mkdir(parents=True, exist_ok=True)
    words = Path(tempfile.mkdtemp(prefix="zoria-journal-"))
    with session("standard", env_extra={"ZORIA_JOURNAL_DIR": str(words)}) as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

        def strata():
            out = subprocess.run([str(ROOT / "bin/zoria-strata"), "--state"], env=env, capture_output=True, text=True, timeout=20).stdout
            return json.loads(out or "{}")

        def duties():
            return json.loads(ipc("strata", "duties", "") or "{}")

        wait(lambda: duties().get("ready"))
        today = json.loads(ipc("strata", "state"))["today"]
        day = datetime.date.fromisoformat(today)
        before = str(day - datetime.timedelta(days=1))
        kept = Path(env["XDG_STATE_HOME"]) / "zoria/strata"
        kept.mkdir(parents=True, exist_ok=True)
        apps = [("firefox", 8, 10), ("org.kde.kate", 10, 12), ("foot", 12.5, 14), ("gimp", 14, 15), ("firefox", 16, 18)]
        for back in range(1, 20):
            use = apps if back == 1 else [("firefox", 9, 9 + back % 7), ("foot", 17, 18)]
            (kept / f"{day - datetime.timedelta(days=back)}.json").write_text(json.dumps({"date": str(day - datetime.timedelta(days=back)), "notes": [{"n": "ideas.md", "s": 45000}],
                "apps": [{"a": a, "s": int(s * H), "e": int(e * H)} for a, s, e in use], "music": [{"t": "Night Owls — Blue Hour", "s": 9 * H, "e": 9 * H + 900}, {"t": "Night Owls — Slow Train", "s": 11 * H, "e": 11 * H + 600}]}))
        (words / f"{before}.md").write_text("A quiet day. The logbook works.")
        ics = words / "cal.ics"
        d = before.replace("-", "")
        ics.write_text(f"BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\nUID:t1\r\nSUMMARY:Dentist\r\nLOCATION:Main St\r\nDTSTART:{d}T090000\r\nDTEND:{d}T100000\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n")
        ipc("action", "setting", "config.calendarSources", str(ics))
        ipc("action", "setting", "config.journalMusic", "true")
        ipc("strata", "taskAdd", "write the report", before)
        ipc("strata", "habitAdd", "water the plants 23:59")
        check(strata() == {}, "nothing of it runs before it is asked for")
        ipc("panel", "open", "strata")
        check(wait(lambda: strata().get("day") == today), "the panel opens its window, on today")
        check(ipc("action", "iconOf", "zoria-strata").endswith("/zoria-strata.svg"), "with its own picture")
        check(wait(lambda: strata().get("songs") is True), "it knows what the shell keeps")
        check(strata()["entries"] == str(words), "and where the words go")
        check(wait(lambda: strata().get("open") == 2), "the tasks and habits are there")
        ipc("strata", "openDay", before)
        check(wait(lambda: strata().get("day") == before), "a day picked elsewhere turns the same window to it")
        check(wait(lambda: strata().get("events") == 1), "with the calendar's event")
        check(strata()["seconds"] == int(8.5 * H) and strata()["plays"] == 2, "and that day's record")
        time.sleep(1.5)
        subprocess.run(["grim", str(SHOTS / "strata-desktop.png")], env=env)
        ipc("strata", "forget", before, "play:0")
        check(wait(lambda: strata().get("plays") == 1), "what the shell forgets is gone from the window")
        ipc("panel", "toggle", "strata")
        check(wait(lambda: strata() == {}), "toggled away, nothing of it is left")
        check((words / f"{before}.md").read_text() == "A quiet day. The logbook works." and len(duties()["tasks"]) == 1, "and the files are as they were")
    print("FAILED: " + "; ".join(failures) if failures else "all good")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
