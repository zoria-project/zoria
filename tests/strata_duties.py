#!/usr/bin/env python3
"""STRATA's tasks and habits with reminders (ROADMAP 59, the user's cut: "just tasks and habits with reminders"), in a
private labwc session. A task for today and one from yesterday show today (the late one first); a time at the end of
the text is its reminder and is announced once when it has come; a habit is there every day and counts its run; a tick
is kept in the file and survives the shell starting again.

    python3 tests/strata_duties.py
"""
import datetime
import json
import os
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import session  # noqa: E402
from shots import ROOT  # noqa: E402

SHOTS = ROOT / ".work/shots"


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    entries = Path(tempfile.mkdtemp(prefix="revish-journal-"))
    with session("VESPER", env_extra={"REVISH_JOURNAL_DIR": str(entries)}) as env:
        def call(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "strata", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def duties(day=""):
            for _ in range(20):
                try:
                    return json.loads(call("duties", day))
                except ValueError:
                    time.sleep(0.5)
            return {}

        time.sleep(5)
        # the session's clock is UTC (tests/lsession.py), so the test's is too
        utc = lambda: datetime.datetime.now(datetime.timezone.utc)
        today = utc().date()
        yesterday = (today - datetime.timedelta(days=1)).isoformat()
        now = utc()
        past = (now - datetime.timedelta(minutes=2)).strftime("%H:%M")
        if now.hour == 0 and now.minute < 3:
            print("SKIP  too close to midnight for a time two minutes ago")
            return 0
        d = duties()
        check((d.get("tasks"), d.get("habits"), d.get("open"), d.get("lastReminder")) == ([], [], 0, "") and d.get("ready"), f"nothing on the list to start with, and ready ({d})")

        plain = call("taskAdd", "write the report", today.isoformat()).strip('"')
        late = call("taskAdd", "post the letter", yesterday).strip('"')
        timed = call("taskAdd", f"call the bank {past}", today.isoformat()).strip('"')
        habit = call("habitAdd", "water the plants 23:59").strip('"')
        time.sleep(1)
        d = duties()
        texts = [t["text"] for t in d["tasks"]]
        check(texts[:1] == ["post the letter"] and set(texts) == {"post the letter", "write the report", "call the bank"}, f"today's tasks, the late one first ({texts})")
        bank = next((t for t in d["tasks"] if t["id"] == timed), {})
        check(bank.get("at") == past and bank.get("text") == "call the bank", f"a time at the end of the text is its time ({bank})")
        check([h["text"] for h in d["habits"]] == ["water the plants"] and d["habits"][0]["at"] == "23:59", "the habit is there, with its time")
        check(d["open"] == 4, f"four things open ({d['open']})")
        check([t["text"] for t in duties(yesterday)["tasks"]] == ["post the letter"], "yesterday holds only what was for yesterday")

        call("remind")
        time.sleep(1.5)
        check(duties()["lastReminder"] in ("TASK call the bank",), f"the task whose time has come is announced ({duties()['lastReminder']})")
        kept = Path(env["XDG_STATE_HOME"]) / "revish/strata/duties.json"
        said = json.loads(kept.read_text()).get("reminded", {})
        check(list(said) == [f"{timed}@{today.isoformat()}"], f"once, and not the habit whose time has not come ({list(said)})")

        # a task is put on any day: one for tomorrow shows there and not today; one whose time passed on a day when no
        # one was logged in is the first thing said at the next chance, as missed
        tomorrow = (today + datetime.timedelta(days=1)).isoformat()
        ahead = call("taskAdd", "renew the passport", tomorrow).strip('"')
        time.sleep(1)
        check("renew the passport" not in [t["text"] for t in duties()["tasks"]], "a task for tomorrow is not on today's list")
        check([t["text"] for t in duties(tomorrow)["tasks"]] == ["renew the passport"], "it is on tomorrow's")
        call("dutyRemove", ahead)
        missed = call("taskAdd", "pay the rent 00:01", yesterday).strip('"')
        call("remind")
        time.sleep(1.5)
        check(duties()["lastReminder"] == "TASK pay the rent", f"what came due on a day gone by is said ({duties()['lastReminder']})")
        call("dutyRemove", missed)
        time.sleep(1)

        # the reminder is set by the bell: a time given later, or taken away
        call("dutyAt", plain, "23:58")
        time.sleep(1)
        check(next(t for t in duties()["tasks"] if t["id"] == plain)["at"] == "23:58", "a reminder set on a task that had none")
        # typed the way a shell takes it: minutes from now, to the minute
        before = utc()
        call("dutyAt", plain, "+5")
        time.sleep(1)
        got = next(t for t in duties()["tasks"] if t["id"] == plain)["at"]
        want = {(before + datetime.timedelta(minutes=5, seconds=x)).strftime("%H:%M") for x in (0, 3)}
        check(got in want, f"+5 is five minutes from now, to the minute ({got})")
        check(call("dutyAt", plain, "25:99") == "false" and next(t for t in duties()["tasks"] if t["id"] == plain)["at"] == got, "a time that is none is refused")
        call("dutyAt", plain, "")
        time.sleep(1)
        check(next(t for t in duties()["tasks"] if t["id"] == plain)["at"] == "", "and taken away again")
        call("dutyToggle", plain, "")
        call("dutyToggle", habit, "")
        call("dutyToggle", habit, yesterday)
        time.sleep(1)
        d = duties()
        check(next(t for t in d["tasks"] if t["id"] == plain)["done"] == today.isoformat(), "a ticked task is done today")
        check(d["habits"][0]["done"] and d["habits"][0]["run"] == 2, f"the habit ticked two days running ({d['habits'][0]})")
        check(d["open"] == 2, f"two left open ({d['open']})")

        # TIMER on a task: a HOURGLASS countdown named after it
        check(call("dutyTimer", plain, "40") == "true", "a countdown started from a task")
        time.sleep(1)
        timers = json.loads(subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "timer", "list"], env=env, capture_output=True, text=True).stdout or "[]")
        check(any(t["duration"] == 40 * 60000 and t["label"] == next(x for x in duties()["tasks"] if x["id"] == plain)["text"] for t in timers),
              f"HOURGLASS counts 40 minutes under the task's name ({timers})")
        check(call("dutyTimer", "no-such-task", "5") == "false", "no countdown for a task that is not there")
        call("dutyTimer", plain, "1")                # a minute; when it runs out, the minute is noted beside the task
        time.sleep(70)
        row = next(t for t in duties()["tasks"] if t["id"] == plain)
        timers = subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "timer", "list"], env=env, capture_output=True, text=True).stdout
        check(row.get("spent") == 1, f"a countdown run out notes its minutes on the task ({row}, {timers})")

        # the list as a calendar of the shell's own, for a phone: timed tasks with an alarm, the daily habit repeating
        cal = (Path(env["XDG_STATE_HOME"]) / "revish/strata/tasks.ics").read_bytes().decode() if (Path(env["XDG_STATE_HOME"]) / "revish/strata/tasks.ics").exists() else ""
        check(cal.startswith("BEGIN:VCALENDAR\r\n") and cal.rstrip().endswith("END:VCALENDAR"), f"STRATA keeps its list as a calendar file ({cal[:40]!r} … {cal[-20:]!r})")
        check("SUMMARY:call the bank" in cal and "BEGIN:VALARM" in cal, "a task with a time is an event with an alarm")
        check("RRULE:FREQ=DAILY" in cal and "SUMMARY:water the plants" in cal, "a habit with a time repeats every day")
        check("SUMMARY:write the report" not in cal, f"a done task is left out")
        # a calendar file of the user's: its event of today stands above the checklist, read only (seen in the picture)
        ics = entries / "cal.ics"
        d = today.strftime("%Y%m%d")
        ics.write_text("BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VEVENT\r\nUID:t1\r\nSUMMARY:Dentist\r\nLOCATION:Main St\r\n"
                       f"DTSTART:{d}T090000Z\r\nDTEND:{d}T100000Z\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n")
        subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", "setting", "config.calendarSources", str(ics)], env=env, capture_output=True)
        time.sleep(2)
        call("open")
        time.sleep(4)
        subprocess.run(["grim", str(SHOTS / "strata-duties.png")], env=env)

        # the test's own shell ends (by its pid, never by the configuration's name: that is the user's shell too) and
        # another starts in its place; the IPC follows it (tests/bin/qs reads REVISH_TEST_QS_PID)
        os.kill(int(env["REVISH_TEST_QS_PID"]), signal.SIGTERM)
        time.sleep(2)
        log = open(Path(env["REVISH_WORK"]) / "shell-again.log", "w")
        again = subprocess.Popen(["qs", "-p", str(ROOT)], env=env, stdout=log, stderr=subprocess.STDOUT)
        env["REVISH_TEST_QS_PID"] = str(again.pid)
        try:
            time.sleep(8)
            d = duties()
            check(d.get("open") == 2 and len(d.get("tasks", [])) == 3, f"it is all there after the shell starts again ({d.get('open')} open)")
            call("dutyRemove", late)
            time.sleep(1)
            check("post the letter" not in [t["text"] for t in duties()["tasks"]], "a task removed is gone")
        finally:
            again.terminate()
            try:
                again.wait(timeout=10)
            except subprocess.TimeoutExpired:
                again.kill()

    print("strata duties: all good" if not fails else f"strata duties: {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
