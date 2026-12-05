"""Safe mode (ROADMAP 35) in a private labwc session: started with REVISH_SAFE=1 (as the session's supervisor does after
the shell died right after starting twice) the shell puts the settings aside, comes up on its defaults and says so;
PUT THEM BACK restores them and reloads; nothing is deleted on the way.

    python3 tests/safe_mode.py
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
failures = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures.append(what)


def main():
    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("GHOST") as env:
        work = Path(env["REVISH_WORK"])

        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

        def state():
            try:
                return json.loads(ipc("action", "safeState") or "{}")
            except ValueError:
                return {}

        def wait(pred, secs=30):
            t0 = time.time()
            while time.time() - t0 < secs:
                s = state()
                if pred(s):
                    return s
                time.sleep(0.3)
            return state()

        s = wait(lambda s: s.get("preset") == "GHOST")
        check(s.get("preset") == "GHOST" and not s.get("safe") and not s.get("notice"), f"an ordinary start: the preset, no safe mode ({s})")
        saved = next(Path(env["XDG_STATE_HOME"]).rglob("settings.json"))
        before = saved.read_text()
        check('"config.presetName": "GHOST"' in before, "the settings are saved")

        os.kill(int((work / "qs.pid").read_text()), signal.SIGKILL)
        time.sleep(1.5)
        env2 = dict(env, REVISH_SAFE="1")
        shell = wl.own_shell(env2, subprocess.Popen(["qs", "-p", str(ROOT)], env=env2, stdout=open(work / "qs-safe.log", "w"), stderr=subprocess.STDOUT))
        (work / "qs.pid").write_text(str(shell.pid))
        env["REVISH_TEST_QS_PID"] = str(shell.pid)
        s = wait(lambda s: s.get("notice"))
        aside = Path(s.get("aside") or "/nonexistent")
        check(s.get("safe") and s.get("notice") and s.get("preset") == "", f"started in safe mode: the defaults, and it says so ({s.get('preset')!r})")
        check(aside.exists() and aside.read_text() == before and aside.parent == saved.parent, "the settings were put aside whole, beside where they were")
        time.sleep(1.5)
        subprocess.run(["grim", str(SHOTS / "safe-mode.png")], env=env, check=True)

        ipc("action", "safeRestore")
        time.sleep(4)
        s = wait(lambda s: s.get("preset") == "GHOST", 40)
        check(s.get("preset") == "GHOST" and not s.get("notice") and not s.get("safe"), f"PUT THEM BACK: the settings are in again and safe mode is off for this session ({s})")
        check(saved.exists() and '"config.presetName": "GHOST"' in saved.read_text(), "and they are the same settings")
        shell.terminate()
    print("safe mode: all good" if not failures else f"safe mode: {len(failures)} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
