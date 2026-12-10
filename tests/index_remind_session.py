#!/usr/bin/env python3
"""INDEX's "Remind Me of This" against a real shell (ROADMAP 76), in a private labwc session: scripts/index-remind.sh is
run as INDEX runs it, and the task is looked for in STRATA's checklist file: its words, its day, its reminder and the
file it is about.

    python3 tests/index_remind_session.py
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
        work = Path(env["REVISH_WORK"])
        duties = Path(env["XDG_STATE_HOME"]) / "revish/strata/duties.json"
        about = work / "quarterly report.txt"
        about.write_text("x")

        def remind(*args):
            r = subprocess.run(["sh", str(ROOT / "scripts/index-remind.sh"), *map(str, args)], env=env, capture_output=True, text=True, timeout=30)
            return r.returncode, r.stdout.strip()

        def tasks():
            for _ in range(20):
                try:
                    return json.loads(duties.read_text())["tasks"]
                except (OSError, ValueError, KeyError):
                    time.sleep(0.3)
            return []

        today = subprocess.run(["date", "+%F"], env=env, capture_output=True, text=True).stdout.strip()
        tomorrow = subprocess.run(["date", "-d", "tomorrow", "+%F"], env=env, capture_output=True, text=True).stdout.strip()

        rc, said = remind(about)
        time.sleep(1)
        got = [t for t in tasks() if t["text"] == "Look at quarterly report.txt"]
        check(rc == 0 and "On STRATA's checklist" in said, f"the script says it is on the checklist ({rc}, {said})")
        check(len(got) == 1 and got[0]["day"] == today and got[0]["at"] == "" and not got[0]["done"], f"the task is in the checklist file, for today, with no reminder ({got})")
        check(bool(got) and got[0].get("file") == str(about), f"and it keeps the file it is about ({got[0].get('file') if got else None})")

        rc, said = remind(about, "tomorrow", "9:05")
        time.sleep(1)
        got = [t for t in tasks() if t["text"] == "Look at quarterly report.txt" and t["day"] == tomorrow]
        check(rc == 0 and len(got) == 1 and got[0]["at"] == "09:05", f"tomorrow 9:05: a task for tomorrow with that reminder ({got})")

        rc, said = remind(about, "+30")
        time.sleep(1)
        timed = [t for t in tasks() if t["text"] == "Look at quarterly report.txt" and t["at"] not in ("", "09:05")]
        check(rc == 0 and len(timed) == 1, f"+30: a task with a reminder half an hour on ({[t['at'] for t in timed]})")

        before = len(tasks())
        rc, said = remind(about, "whenever")
        check(rc == 2 and len(tasks()) == before, "not a time: refused, and nothing is added")

    print(f"\n{len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
