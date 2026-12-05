#!/usr/bin/env python3
"""STRATA, the day journal (PRESETS D42; services/Journal.qml, modules/panels/StrataPanel.qml), in a private labwc session
(tests/lsession.py). A day kept earlier shows as the logbook: its applications in time, the totals, the music; the month
marks it; your words for it go into that day's markdown file and come back when the day is shown again. The entries
folder is the test's own (REVISH_JOURNAL_DIR), never ~/Documents/Journal. A shot goes to .work/shots.

    python3 tests/strata_panel.py
"""
import datetime
import json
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
        print(("ok    " if ok else "FAIL  ") + what)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    entries = Path(tempfile.mkdtemp(prefix="revish-journal-"))
    with session("VESPER", env_extra={"REVISH_JOURNAL_DIR": str(entries)}) as env:
        def call(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "strata", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def state():
            try:
                return json.loads(call("state") or "{}")
            except ValueError:
                return {}

        time.sleep(4)
        s = state()
        today = s.get("today", "")
        check(today == datetime.date.today().isoformat(), f"it knows today ({today})")
        yesterday = (datetime.date.fromisoformat(today) - datetime.timedelta(days=1)).isoformat()
        kept = Path(env["XDG_STATE_HOME"]) / "revish/strata"
        kept.mkdir(parents=True, exist_ok=True)
        (kept / f"{yesterday}.json").write_text(json.dumps({"date": yesterday,
            "apps": [{"a": "alacritty", "s": 9 * 3600, "e": 11 * 3600 + 1800}, {"a": "firefox", "s": 11 * 3600 + 2400, "e": 12 * 3600 + 1800},
                     {"a": "alacritty", "s": 13 * 3600, "e": 14 * 3600}],
            "music": [{"t": "An Artist — A Record", "s": 10 * 3600, "e": 11 * 3600}],
            "notes": [{"n": "list.md", "s": 13 * 3600 + 600}]}))

        call("open")
        call("scan")
        time.sleep(1.5)
        check(state().get("open"), "the panel opens")
        call("showDay", yesterday)
        time.sleep(1.5)
        s = state()
        check(s.get("viewDate") == yesterday and len(s.get("view", {}).get("apps", [])) == 3, f"a day kept earlier shows ({len(s.get('view', {}).get('apps', []))} spans)")
        totals = s.get("totals", [])
        check(totals and totals[0]["app"] == "alacritty" and totals[0]["s"] == 3 * 3600 + 1800, f"the time in each application, most first ({totals[:2]})")
        check(yesterday in s.get("known", []), "the month marks the day")
        subprocess.run(["grim", str(SHOTS / "strata-day.png")], env=env)

        call("setEntry", "A quiet day. The logbook works.")
        time.sleep(2.5)
        md = entries / f"{yesterday}.md"
        check(md.exists() and md.read_text() == "A quiet day. The logbook works.", "your words go into that day's markdown file")
        check(not (entries / f"{today}.md").exists(), "and nowhere else")
        call("showDay", today)
        time.sleep(1.2)
        call("showDay", yesterday)
        time.sleep(1.2)
        check(state().get("entry") == "A quiet day. The logbook works.", "and come back when the day is shown again")
        subprocess.run(["grim", str(SHOTS / "strata-entry.png")], env=env)
    print("strata: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
