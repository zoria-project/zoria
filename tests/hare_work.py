"""The desktop rabbit while the computer works (ROADMAP 226; modules/desktop/HareChore.qml), in a private Wayfire session: a
long job is a kettle on a fire, a download is a catch on its line, and a click on what is ready opens it.

    python3 tests/hare_work.py
"""
import json
import os
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from shots import ROOT  # noqa: E402
from wsession import session  # noqa: E402

SHOTS = ROOT / ".work/shots"
failures = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures.append(what)


def main():
    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("GHOST", env_extra={"ZORIA_HARE_SOON": "2"}, plugins_extra=("stipc",)) as env:
        def call(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

        def told(*a):
            try:
                return json.loads(call(*a) or "{}")
            except ValueError:
                return {}

        def state():
            return told("rabbit", "state")

        def chore():
            return state().get("chore") or {}

        def wait(pred, secs=10):
            t0 = time.time()
            while time.time() - t0 < secs:
                if pred():
                    return True
                time.sleep(0.15)
            return pred()

        def click(x, y):
            wl.wayfire_call(env, "stipc/move_cursor", {"x": int(x), "y": int(y)})
            time.sleep(0.2)
            wl.wayfire_call(env, "stipc/feed_button", {"combo": "BTN_LEFT", "mode": "full"})

        def picture(name):
            time.sleep(0.6)
            subprocess.run(["grim", str(SHOTS / name)], env=env)

        def setting(key, value):
            call("action", "setting", "config." + key, json.dumps(value))

        def shut():
            if told("overlays", "state").get("launcher"):
                call("launcher", "toggle")
            wait(lambda: told("overlays", "state").get("launcher") is False, 4)
            time.sleep(0.6)

        def job(command):                      # as you start one: ">" in the launcher, and the launcher closed again
            call("launcher", "toggle")
            wait(lambda: told("action", "launcherState").get("shown") is not False, 4)
            time.sleep(0.8)
            subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", ">" + command, "-s", "200", "-k", "Return"], env=env)
            wait(lambda: any(command in j["name"] for j in told("jobs", "list") or []), 4)
            shut()

        def tap():
            x, up = chore()["at"]
            click(x, H - up)

        def windows():
            return [v for v in wl.wayfire_call(env, "window-rules/list-views") if v.get("role") == "toplevel"]

        def titles():
            return [v.get("app-id", "") for v in windows()]

        def clear():                           # a window over the rabbit would take the next click
            for v in windows():
                wl.wayfire_call(env, "window-rules/close-view", {"id": v["id"]})
            return wait(lambda: not windows(), 6)

        H = wl.wayfire_call(env, "window-rules/list-outputs")[0]["geometry"]["height"]
        work = Path(env["ZORIA_WORK"])
        wait(lambda: call("lock", "state") != "", 20)
        time.sleep(2)
        setting("desktopHare", True)
        check(wait(lambda: chore().get("kind") == ""), f"with nothing to do it does nothing ({state()})")
        if state().get("asleep"):
            call("rabbit", "act", "wake")

        # ---- the kettle
        job("sleep 15")
        check(wait(lambda: chore().get("working") and chore().get("kind") == "kettle", 9), f"a long job: a kettle ({chore()})")
        check(chore().get("big") is False, "on a small fire at first")
        picture("hare-kettle.png")
        where = state()["at"]
        check(wait(lambda: chore().get("big") is True, 12), "and a larger one, the longer it takes")
        picture("hare-kettle-big.png")
        check(state()["at"] == where, "it stays by it")
        check(wait(lambda: chore().get("over") is True, 14), f"the job ends, the water is ready ({chore()})")
        check(chore().get("label", "").startswith("sleep 15  0:1") and chore()["label"].endswith("✓"), f"with its name and time ({chore().get('label')!r})")
        picture("hare-kettle-done.png")
        tap()
        check(wait(lambda: told("overlays", "state").get("launcher") is True, 4), "a click opens the jobs")
        picture("hare-kettle-jobs.png")
        foot = Image.open(SHOTS / "hare-kettle-jobs.png").convert("RGB").crop((900, 596, 1018, 620))          # left of BACK
        check(not any(r > 150 and g < 90 for r, g, b in (foot.getpixel((x, y)) for x in range(foot.width) for y in range(foot.height))), "where nothing offers to stop what has ended")
        shut()
        check(wait(lambda: chore().get("kind") == "", 4), "and the kettle is put away")
        job("sleep 5; false")
        check(wait(lambda: chore().get("over") is True, 14) and chore()["label"].endswith("✕"), f"one that failed says so ({chore().get('label')!r})")
        tap()
        time.sleep(1)
        shut()
        # one in a terminal, not the shell's own: seen because a kettle is on already
        job("sleep 12")
        wait(lambda: chore().get("working"), 9)
        there = work / "zoria-hare-build"
        there.mkdir()
        (there / "Makefile").write_text("all:\n\t@sleep 17\n")
        build = subprocess.Popen(["make"], cwd=there, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        wait(lambda: chore().get("over") is True, 16)
        tap()
        time.sleep(1)
        shut()
        check(wait(lambda: chore().get("kind") == "kettle" and not chore().get("over"), 8), f"a build in a terminal has its kettle too ({chore()})")
        build.wait(30)
        check(wait(lambda: chore().get("over") is True, 10) and chore()["label"].startswith(("make  0:1", "make  0:2")), f"and is told when it ends ({chore().get('label')!r})")
        tap()
        check(wait(lambda: any("files" in t for t in titles()), 12) and chore().get("kind") == "", f"a click opens its folder ({titles()})")
        check(clear(), "and that window is closed again")

        # ---- the rod: SIPHON's own list, written here, so nothing is fetched
        wait((Path(env["XDG_CONFIG_HOME"]) / "siphon/siphon.json").exists, 10)
        time.sleep(1)
        listing = Path(env["XDG_RUNTIME_DIR"]) / "siphon.json"
        try:
            os.kill(json.loads(listing.read_text())["pid"], 15)
            time.sleep(1)
        except (OSError, ValueError, KeyError):
            pass
        got = work / "got"
        got.mkdir()
        (got / "a film.mkv").write_text("x")

        def load(pct, status="running", ident=7):
            new = listing.with_suffix(".new")
            new.write_text(json.dumps({"pid": os.getpid(), "jobs": [{"id": ident, "key": "", "url": "https://example.org/a", "title": "a film", "pct": pct,
                                                                     "status": status, "file": str(got / "a film.mkv") if status == "done" else ""}]}))
            new.replace(listing)

        load(0.05)
        check(wait(lambda: chore().get("working") and chore().get("kind") == "rod", 12), f"a download: the rod ({chore()})")
        picture("hare-rod.png")
        load(0.7)
        check(wait(lambda: chore().get("pct") == 0.7, 8), "the catch comes up as it is loaded")
        picture("hare-rod-70.png")
        x, up = state()["at"]
        wl.wayfire_call(env, "stipc/move_cursor", {"x": int(x), "y": int(H - up)})
        time.sleep(0.2)
        wl.wayfire_call(env, "stipc/feed_button", {"combo": "BTN_LEFT", "mode": "press"})
        for i in range(1, 13):
            wl.wayfire_call(env, "stipc/move_cursor", {"x": int(x - i * 20), "y": int(H - up - i * 15)})
            time.sleep(0.03)
        check(wait(lambda: state()["held"] and chore()["working"] is False, 3), "picked up, it lets the rod be")
        now = state()["at"]
        check(abs(now[0] - (x - 240)) < 24 and abs(now[1] - (up + 180)) < 24, f"and is where the pointer is ({now}, from {x}, {up})")
        picture("hare-rod-held.png")
        wl.wayfire_call(env, "stipc/feed_button", {"combo": "BTN_LEFT", "mode": "release"})
        check(wait(lambda: chore()["working"] and not state()["held"], 6), "let go, it fishes there")
        check(abs(state()["at"][0] - (x - 240)) < 24, f"in its new place ({state()['at']})")
        load(1, "done")
        check(wait(lambda: chore().get("over") is True, 8), "done, it hangs there")
        check(wait(lambda: "scallop" in state()["rooms"][-1]["finds"], 4), "and lies in the burrow too")
        picture("hare-rod-done.png")
        tap()
        check(wait(lambda: any("files" in t for t in titles()), 12), f"a click shows the file in its folder ({titles()})")
        check(wait(lambda: chore().get("kind") == "", 4), "and the rod is put away")
        load(0.3, ident=8)
        check(wait(lambda: chore().get("kind") == "rod", 12), "another one")
        load(0.3, "cancelled", ident=8)
        check(wait(lambda: chore().get("kind") == "", 8), "called off: no catch")
        load(0.5, ident=9)
        wait(lambda: chore().get("working"), 12)
        setting("hareSide", "left")
        check(wait(lambda: chore().get("working") is True, 8), f"at the left side it looks the other way ({chore()})")
        picture("hare-rod-left.png")
        load(0.5, "cancelled", ident=9)
        saved = next(Path(env["XDG_STATE_HOME"]).rglob("hare.json")).read_text()
        check("film" not in saved.replace('"film"', "") and "sleep" not in saved, "nothing of the job or the file is kept")
        log = call("rabbit", "state")
        check(bool(log), "it is still there")
        setting("desktopHare", False)
    print("FAILED: " + "; ".join(failures) if failures else "all good")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
