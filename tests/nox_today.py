"""NOX and STRATA's day (ROADMAP 76) in a private labwc session: desktop.md, the page NOX reads with every request,
has "today" (the checklist's tasks and habits and the calendar's events), and task:WORDS is an action NOX may ask for
when it was asked to remember something; like every action it runs only after the user's click (here the approved
action is asked for as the program asks for it). With NOX switched off for STRATA, neither is there. No model is used.

    python3 tests/nox_today.py
"""
import datetime
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path
from urllib.parse import quote

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402

fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def main():
    tmp = Path(tempfile.mkdtemp(prefix="zoria-nox-today-"))
    today = datetime.date.today()
    ics = tmp / "dentist.ics"
    ics.write_text("BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\nUID:t1@test\r\nSUMMARY:Dentist\r\nLOCATION:Main street 4\r\n"
                   f"DTSTART:{today:%Y%m%d}T150000\r\nDTEND:{today:%Y%m%d}T160000\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n")
    with session("STANDARD", extra={"config.calendarSources": str(ics)}) as env:
        def call(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def duties(day=""):
            try:
                return json.loads(call("strata", "duties", day) or "{}")
            except ValueError:
                return {}

        t0 = time.time()
        while time.time() - t0 < 20 and not duties().get("ready"):
            time.sleep(0.4)
        call("strata", "taskAdd", "water the plants 18:00", today.isoformat())
        md = ""
        t0 = time.time()
        while time.time() - t0 < 20 and "Dentist" not in md:
            time.sleep(0.5)
            md = call("nox", "desktop")
        today_part = md.split("## today", 1)[1].split("\n## ", 1)[0] if "## today" in md else ""
        check("[ ] task: water the plants · 18:00" in today_part, "desktop.md: today's task with its time")
        check("event: Dentist · 15:00–16:00 · Main street 4" in today_part, "and the calendar's event with its hours and place")
        check("task:WORDS" in md, "task:WORDS is among the actions it may ask for")

        check(call("nox", "allows", "task:call the bank 14:30") == "true" and call("nox", "allows", "task:tomorrow renew the passport") == "true",
              "a task for today or tomorrow is allowed")
        check(call("nox", "allows", "task:") == "false" and call("nox", "allows", "task:  ") == "false" and call("nox", "allows", "task:" + "x" * 201) == "false",
              "an empty or overlong one is not")

        check(call("nox", "act", quote("task:call the bank 14:30")).startswith("put on the checklist: call the bank"), "done, and it says what it did")
        call("nox", "act", quote("task:tomorrow renew the passport, and the card"))
        time.sleep(1.5)
        now = duties()
        later = duties((today + datetime.timedelta(days=1)).isoformat())
        check(any(t["text"] == "call the bank" and t.get("at") == "14:30" for t in now.get("tasks", [])), "the approved task:… is on today's checklist with its reminder")
        check(any(t["text"] == "renew the passport, and the card" for t in later.get("tasks", [])) and not any(t["text"] == "renew the passport, and the card" for t in now.get("tasks", [])),
              "task:tomorrow … lands on tomorrow")
        check("call the bank" in call("nox", "desktop"), "and the next desktop.md shows it")

        call("action", "setting", "config.noxInStrata", "false")
        time.sleep(0.6)
        md = call("nox", "desktop")
        check("## today" not in md and "task:WORDS" not in md and "Dentist" not in md, "NOX off for STRATA: the day is not on its page")
        n = len(duties().get("tasks", []))
        check(call("nox", "act", quote("task:should not appear")) == "", "nothing is done")
        time.sleep(1)
        check(call("nox", "allows", "task:anything") == "false" and len(duties().get("tasks", [])) == n, "and it cannot make a task")
    print("nox today: all good" if not fails else f"nox today: {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
