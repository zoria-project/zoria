#!/usr/bin/env python3
"""The song clock follows the player when the same song starts over (ROADMAP 46), in a private labwc session.

    python3 tests/media_clock.py

A stub player runs one song whose title and id never change. The shell's clock (what CONTROL and TAPEDECK show: both
read services/Media.qml) must follow it: restarted halfway without a word, rewound without a word, sought through the
shell's own seek bar, and wrapped at the end by repeat-one.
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
        def clock():
            out = subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "media", "clock"], env=env, capture_output=True, text=True, timeout=30).stdout.strip()
            try:
                return json.loads(out)
            except ValueError:
                return {"pos": -1, "length": 0, "plays": 0}

        def player(method, *args):
            out = subprocess.run(["gdbus", "call", "--session", "--dest", "org.mpris.MediaPlayer2.clockstub", "--object-path", "/org/mpris/MediaPlayer2",
                                  "--method", method, *args], env=env, capture_output=True, text=True).stdout
            return out

        def theirs():
            return float(player("org.revish.Test.Now").strip("(), \n"))

        def follows(what, within=4.0, slack=1.5):
            """the shell's clock is at the player's, at the latest `within` seconds from now"""
            end = time.time() + within
            while True:
                mine, real = clock()["pos"], theirs()
                if abs(mine - real) <= slack or time.time() >= end:
                    break
                time.sleep(0.3)
            check(abs(mine - real) <= slack, f"{what} (the shell says {mine:.1f} s, the player {real:.1f} s)")

        time.sleep(5)
        stub = subprocess.Popen([sys.executable, str(ROOT / "tests/mpris_clock_stub.py")], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        end = time.time() + 20
        while time.time() < end and clock()["length"] < 1:
            time.sleep(0.5)
        check(abs(clock()["length"] - 60) < 0.5, f"the shell sees the song, a minute long ({clock()})")
        time.sleep(5)
        follows("the clock runs with the player")
        player("org.revish.Test.Jump", "30.0", "true")
        follows("a jump the player announces is followed", within=2.0)
        plays = clock()["plays"]
        player("org.revish.Test.Jump", "0.0", "false")
        follows("the same song restarted halfway, without a word: the clock goes back to the start")
        check(clock()["plays"] == plays + 1, f"and it counts as a new play ({plays} -> {clock()['plays']})")
        time.sleep(12)
        player("org.revish.Test.Jump", "4.0", "false")
        follows("rewound without a word: the clock goes back with it")
        subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "media", "seek", "0.75"], env=env, capture_output=True, text=True, timeout=30)
        time.sleep(1.5)
        check(abs(theirs() - 46.5) < 2.5, f"the shell's own seek reaches the player ({theirs():.1f} s for three quarters of a minute)")
        follows("and the clock stays with it", within=2.0)
        subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "media", "seek", "0.25"], env=env, capture_output=True, text=True, timeout=30)
        time.sleep(1.5)
        follows("sought backwards the same way", within=2.0)
        plays = clock()["plays"]
        player("org.revish.Test.Jump", "57.0", "true")
        time.sleep(6.5)                                           # the song ends and starts over by itself
        check(theirs() < 6, f"the player wrapped to the start ({theirs():.1f} s)")
        follows("repeat one at the end: the clock starts over too")
        check(clock()["plays"] == plays + 1, f"and that is one more play ({plays} -> {clock()['plays']})")
        stub.terminate()
    print("media clock: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
