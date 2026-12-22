#!/usr/bin/env python3
"""An app's wish to keep the screen lit, in a private Wayfire: while bin/zoria-portal's file names one, the bar's idle
inhibitor holds a real swayidle off; once it is empty swayidle's timeout comes. Nothing locks or sleeps here.

    python3 tests/keep_awake.py [PRESET]
"""
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from wsession import session  # noqa: E402


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    with session(sys.argv[1] if len(sys.argv) > 1 else "STANDARD", extra={"config.crtEffects": False}) as env:
        awake, came = Path(env["XDG_RUNTIME_DIR"]) / "zoria-awake.json", Path(env["ZORIA_WORK"]) / "came"

        def write(text):
            awake.with_suffix(".tmp").write_text(text)
            awake.with_suffix(".tmp").replace(awake)
            time.sleep(1)

        def idle(seconds):
            came.unlink(missing_ok=True)
            p = subprocess.Popen(["swayidle", "-w", "timeout", "2", f"touch {came}"], env=env, stderr=subprocess.DEVNULL)
            time.sleep(seconds)
            p.terminate()
            p.wait(5)
            return came.exists()

        time.sleep(3)
        check(not awake.exists() and idle(4), "nobody asks: the timeout comes")
        write('[{"who":"Fox","why":"A film"}]')                       # made after the shell started, as at a login
        check(not idle(5), "an app asks: it does not")
        write("[]")
        check(idle(4), "the app is done: it comes again")
    print("\n" + (f"{len(fails)} failed" if fails else "all good"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
