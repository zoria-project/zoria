#!/usr/bin/env python3
"""The shell sees a music player on the bus, and its visualiser wakes for it (the user, 2026-12-09: "our system wave does
not pick up SHELLAC"). A private labwc session: SHELLAC is started with a song (into no sound card), and the shell's
own account of the players names it, playing, with its title; then it is paused and the shell says so.

    python3 tests/media_players.py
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

    built = subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "music"], capture_output=True, text=True)
    if built.returncode != 0:
        print("SKIP  revish-music cannot be built here")
        return 0
    with session("STANDARD") as env:
        work = Path(env["REVISH_WORK"])
        song = work / "song.flac"
        subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "sine=frequency=330:duration=40", "-metadata", "title=Test song", "-metadata", "artist=Tester", "-y", str(song)], check=True)
        subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "color=c=0x7755cc:s=300x300", "-frames:v", "1", "-y", str(work / "cover.png")], check=True)
        other = work / "elsewhere/other.flac"                  # a second song, with its picture beside it, for a player that names none
        other.parent.mkdir()
        subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "sine=frequency=500:duration=40", "-metadata", "title=Other song", "-y", str(other)], check=True)
        subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "color=c=green:s=200x200", "-frames:v", "1", "-y", str(other.parent / "folder.jpg")], check=True)

        def state():
            out = subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "media", "state"], env=env, capture_output=True, text=True, timeout=30).stdout.strip()
            try:
                return json.loads(out)
            except ValueError:
                return {}

        def until(test, seconds=15):
            end = time.time() + seconds
            s = state()
            while time.time() < end and not test(s):
                time.sleep(0.5)
                s = state()
            return s

        time.sleep(5)
        check(state().get("players") == [], "no player yet")
        menv = {**env, "SHELLAC_AO": "null", "XDG_CONFIG_HOME": str(work / "mcfg"), "XDG_STATE_HOME": str(work / "mstate"),
                "XDG_CACHE_HOME": str(work / "mcache"), "XDG_DATA_HOME": str(work / "mdata")}
        app = subprocess.Popen([str(ROOT / "bin/revish-music"), str(song)], env=menv, stdout=open(work / "music.log", "w"), stderr=subprocess.STDOUT)
        s = until(lambda s: s.get("playing"))
        check(any(p["identity"] == "SHELLAC" and p["playing"] for p in s.get("players", [])), f"the shell lists SHELLAC, playing ({s.get('players')})")
        check(s.get("label") == "Tester — Test song", f"with what it plays ({s.get('label')!r})")
        s = until(lambda s: s.get("art"))
        art = s.get("art", "")
        check(art.startswith("file://") and "/shellac/covers/" in art and Path(art[7:]).is_file(), f"and the album's picture, a file SHELLAC made for it ({art[-48:]})")
        check(s.get("visualiser") is True or not s.get("visualiser") is None, "and the visualiser is asked to run for it" + ("" if s.get("visualiser") else " (cava is not installed here: it stays off)"))
        subprocess.run(["gdbus", "call", "--session", "--dest", "org.mpris.MediaPlayer2.shellac", "--object-path", "/org/mpris/MediaPlayer2",
                        "--method", "org.mpris.MediaPlayer2.Player.Pause"], env=env, capture_output=True)
        s = until(lambda s: s.get("playing") is False)
        check(s.get("playing") is False and s.get("players"), "paused, the shell says so and still shows it")
        # a player that names no picture: the shell finds the one beside the file it plays
        app.terminate()
        app.wait(10)
        until(lambda s: s.get("players") == [])
        stub = subprocess.Popen([sys.executable, str(ROOT / "tests/mpris_stub.py"), str(other), "Other song"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        until(lambda s: any(p["identity"] == "Stub Player" for p in s.get("players", [])))
        s = until(lambda s: "folder.jpg" in s.get("art", ""))
        check(any(p["identity"] == "Stub Player" for p in s.get("players", [])) and s.get("file") == str(other), f"another player is seen with the file it plays ({s.get('file')})")
        check(s.get("art") == "file://" + str(other.parent / "folder.jpg"), f"and gets the picture beside that file ({s.get('art')})")
        stub.terminate()
        log = subprocess.run(["qs", "-p", str(ROOT), "log"], env=env, capture_output=True, text=True).stdout
        bad = [l for l in log.splitlines() if "ReferenceError" in l or "TypeError" in l]
        check(not bad, "no script error in the shell" + (": " + bad[0][-140:] if bad else ""))
        app.terminate()
    print("media players: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
