"""The shell's own lock (services/ShellLock.qml, modules/lock/LockScreen.qml, PRESETS D44) in a private labwc session.

GHOST locks through scripts/labwc-lock.sh, as Super+L, the idle lock and the lock before sleep do; a wrong and then the
right password are typed into the lock surface with wtype; the lock holds through a reload of the shell, a preset switch
waits for the unlock, and a crash of the shell leaves the compositor locked until the next shell locks again. A preset
without the scan falls back to hyprlock: tests/bin/hyprlock, a stub that only notes the call. Never the real hyprlock.

No PAM: the session runs with ZORIA_TEST_LOCK_PASSWORD, which ShellLock checks instead (only under ZORIA_TEST, which the
session scripts refuse). What was typed never shows in the IPC state or the shell's log.

    python3 tests/lock_session.py          # shots in .work/shots/lock-*.png
"""
import json
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from lsession import ROOT, session  # noqa: E402

SHOTS = ROOT / ".work/shots"
PASSWORD = "test-lock-pass"
WRONG = "not-the-pass"
failures = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures.append(what)


def main():
    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("GHOST", extra={"config.lockScan": True}, env_extra={"ZORIA_TEST_LOCK_PASSWORD": PASSWORD}) as env:
        work = Path(env["ZORIA_WORK"])
        seen = []

        def call(target, *a):
            out = subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", target, *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()
            seen.append(out)
            return out

        def st():
            try:
                return json.loads(call("lock", "state") or "{}")
            except ValueError:
                return {}

        def wait(pred, secs=10):
            t0 = time.time()
            while time.time() - t0 < secs:
                s = st()
                if pred(s):
                    return s
                time.sleep(0.2)
            return st()

        def shot(name):
            subprocess.run(["grim", str(SHOTS / f"lock-{name}.png")], env=env, check=True)

        def lock_script():
            return subprocess.run(["sh", str(ROOT / "scripts/labwc-lock.sh")], env=env, capture_output=True, text=True, timeout=30)

        def typ(text):
            subprocess.run(["wtype", text], env=env, check=True, timeout=10)

        def enter():
            subprocess.run(["wtype", "-k", "Return"], env=env, check=True, timeout=10)

        calls = work / "hyprlock.calls"
        s = st()
        check(s.get("scan") is True and s.get("locked") is False, f"GHOST has the scan, nothing locked yet ({s})")

        r = lock_script()
        s = st()
        check(r.returncode == 0 and s.get("locked") and s.get("secure"), f"labwc-lock.sh: the shell took the lock and labwc confirmed it ({r.returncode}, {s})")
        check(not calls.exists(), "and hyprlock was not asked")
        time.sleep(1.2)
        shot("idle")
        r = lock_script()
        check(r.returncode == 0 and not calls.exists(), "locking again while locked: nothing more (no hyprlock either)")

        typ(WRONG)
        s = wait(lambda s: s.get("phase") == "typing", 5)
        check(s.get("phase") == "typing", "keys reach the lock surface (wtype)")
        shot("typing")
        enter()
        s = wait(lambda s: s.get("phase") == "fail", 5)
        check(s.get("phase") == "fail" and s.get("attempts") == 1 and s.get("locked"), f"a wrong password: NO MATCH, attempt 1, still locked ({s.get('phase')}, {s.get('attempts')})")
        time.sleep(0.15)
        shot("fail")
        s = wait(lambda s: s.get("phase") == "idle", 5)
        check(s.get("phase") == "idle" and s.get("locked"), "then the field is ready again")

        # a reload of the shell (as an edit of its files or a crash restart would) keeps it locked
        call("action", "run", "reload")
        time.sleep(1.0)
        s = st()
        check(s.get("locked") and s.get("secure") and s.get("reloadAfter") is True, f"a reload asked for while locked waits for the unlock ({s})")

        typ(PASSWORD)
        enter()
        s = wait(lambda s: s.get("phase") == "ok", 5)
        check(s.get("phase") == "ok", "the right password: IDENTITY CONFIRMED")
        shot("confirmed")
        s = wait(lambda s: not s.get("locked"), 5)
        check(not s.get("locked"), "then unlocked")
        time.sleep(4)                            # the reload it waited for happens now
        s = wait(lambda s: "locked" in s, 30)
        check(s.get("locked") is False and s.get("scan") is True, f"the deferred reload ran after the unlock and the shell is back ({s})")
        time.sleep(0.5)
        shot("after")

        # a crash while locked: the compositor stays locked; the next shell locks again from the mark it left
        r = lock_script()
        s = st()
        check(r.returncode == 0 and s.get("secure"), "locked again")
        pid = int((work / "qs.pid").read_text())
        os.kill(pid, signal.SIGKILL)
        time.sleep(1.5)
        mark = Path(env["XDG_RUNTIME_DIR"], "zoria-locked")
        check(mark.exists() and mark.read_text().strip() == "locked", "the dead shell left its mark")
        shot("crashed")
        shell = wl.own_shell(env, subprocess.Popen(["qs", "-p", str(ROOT)], env=env, stdout=open(work / "qs3.log", "w"), stderr=subprocess.STDOUT))
        (work / "qs.pid").write_text(str(shell.pid))
        env["ZORIA_TEST_QS_PID"] = str(shell.pid)
        s = wait(lambda s: s.get("secure"), 40)
        check(s.get("locked") and s.get("secure"), f"the next shell locked again by itself and labwc gave it the lock ({s})")
        time.sleep(1.0)
        shot("relocked")
        typ(PASSWORD)
        enter()
        s = wait(lambda s: not s.get("locked"), 8)
        check(not s.get("locked") and not (mark.exists() and mark.read_text().strip()), "and the password opens it; the mark is gone")

        # Delete is a key, not a letter of the password; and a lock asked for in the half second of IDENTITY CONFIRMED holds
        r = lock_script()
        time.sleep(0.8)
        subprocess.run(["wtype", "-k", "Delete"], env=env, check=True, timeout=10)
        time.sleep(0.3)
        check(st().get("phase") == "idle", f"Delete types nothing ({st().get('phase')})")
        typ(PASSWORD)
        enter()
        s = wait(lambda s: s.get("phase") == "ok", 5)
        call("lock", "now")
        time.sleep(1.5)
        s = st()
        check(s.get("locked") and s.get("secure") and s.get("phase") == "idle", f"locked again just after the right password: it stays locked ({s})")
        typ(PASSWORD)
        enter()
        s = wait(lambda s: not s.get("locked"), 8)
        check(not s.get("locked"), "and the password opens it once more")

        # another preset: hyprlock (the stub) locks instead
        call("action", "setting", "config.lockScan", "false")
        time.sleep(0.5)
        r = lock_script()
        s = st()
        check(r.returncode != 0 and calls.exists() and len(calls.read_text().splitlines()) == 1 and not s.get("locked"),
              f"without the scan labwc-lock.sh hands over to hyprlock (the stub was asked: {calls.read_text().strip() if calls.exists() else '-'})")

        logs = "".join(p.read_text(errors="replace") for p in work.glob("qs*.log"))
        leaked = [w for w in (PASSWORD, WRONG) if any(w in out for out in seen) or w in logs]
        check(not leaked, f"what was typed is in no IPC answer and no log ({len(seen)} answers read; leaked: {leaked})")
        shell.terminate()
    print("lock: all good" if not failures else f"lock: {len(failures)} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
