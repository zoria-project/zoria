"""ALMANAC on a machine without systemd: a private session told it is OpenRC's, with a crontab that is a file of the test's.
The panel shows the crontab alone (no systemd tabs), with the names ZORIA gave its lines; the wizard writes a new line and
DELETE takes it out again; the shell comes up without a warning.

    python3 tests/openrc_panel.py
"""
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, wl  # noqa: E402
from wsession import session  # noqa: E402

SHOTS = ROOT / ".work/shots"
failures = []
WIZARD = 194                    # where its first field is


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures.append(what)


def main():
    import os
    SHOTS.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        (d / "table").write_text("*/20 * * * * fetch-mail\n# ZORIA: backup — every night\n0 2 * * * tar c notes > notes.tar\n")
        for name, body in {"crontab": f'case "$1" in -l) cat "{d}/table";; -) cat > "{d}/new"; mv "{d}/new" "{d}/table";; esac',
                           "rc-status": 'case "$*" in *--user*) ;; *) echo cronie;; esac',
                           "journalctl": f'echo "$*" >> "{d}/asked"', "systemd-analyze": f'echo "$*" >> "{d}/asked"'}.items():
            (d / name).write_text("#!/bin/sh\n" + body + "\n")
            (d / name).chmod(0o755)
        with session("GHOST", plugins_extra=("stipc",), env_extra={"ZORIA_INIT": "openrc", "PATH": f"{wl.TEST_BIN}:{d}:{os.environ['PATH']}"}) as env:
            work = Path(env["ZORIA_WORK"])

            def ipc(*a):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

            ipc("panel", "open", "sched")
            time.sleep(4)
            state = json.loads(ipc("panel", "state", "sched") or "{}")
            check(state.get("open") is True, "ALMANAC opens")
            subprocess.run(["grim", str(SHOTS / "openrc-almanac.png")], env=env, check=True, timeout=20)

            def click(x, y, n=1):
                wl.wayfire_call(env, "stipc/move_cursor", {"x": x, "y": y})
                time.sleep(0.3)
                for _ in range(n):
                    wl.wayfire_call(env, "stipc/feed_button", {"combo": "BTN_LEFT", "mode": "full"})
                    time.sleep(0.4)
                time.sleep(0.4)

            before = (d / "table").read_text()
            click(390, 146)                                          # + NEW TIMER
            for y, words in ((WIZARD, "tidy"), (WIZARD + 34, "echo 100%"), (WIZARD + 68, "every 15min")):
                click(700, y)
                subprocess.run(["wtype", "-s", "200", "-k", "Shift_L", "-d", "15", words], env=env, timeout=20)
            time.sleep(1)
            subprocess.run(["grim", str(SHOTS / "openrc-wizard.png")], env=env, check=True, timeout=20)
            click(345, 662)                                          # CREATE + ENABLE
            time.sleep(1.5)
            check((d / "table").read_text() == before + "# ZORIA: tidy\n*/15 * * * * echo 100\\%\n", f"the wizard adds its line and leaves the others ({(d / 'table').read_text()!r})")
            subprocess.run(["grim", str(SHOTS / "openrc-added.png")], env=env, check=True, timeout=20)
            click(500, 225)                                          # the third line, then DELETE twice: it asks once
            click(592, 579, 2)                                       # above what the last command said
            time.sleep(1.5)
            check((d / "table").read_text() == before, f"DELETE takes that line out alone ({(d / 'table').read_text()!r})")
            log = "\n".join(p.read_text(errors="replace") for p in work.glob("*.log"))
            bad = [x for x in log.splitlines() if ("Sched" in x or "Compositor.qml" in x or "SleepLock" in x or "cron.js" in x) and ("WARN" in x or "ERROR" in x)]
            check(not bad, f"no warning from what was changed {bad[:3]}")
            check(not (d / "asked").exists(), "the journal and systemd-analyze are not asked")
            calls = (work / "machine.calls").read_text() if (work / "machine.calls").exists() else ""
            check("systemctl" not in calls, f"nothing is asked of systemctl ({calls.strip()[:120]!r})")
    print("FAILED" if failures else "all right")
    return bool(failures)


if __name__ == "__main__":
    sys.exit(main())
