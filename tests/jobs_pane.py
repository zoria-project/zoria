#!/usr/bin/env python3
"""The launcher's > jobs lists a build started outside the shell with its live output (PRESETS D56), and a screenshot's
notice gets the text in the picture (D57): one private Wayfire session. Pictures: tests/out/jobs-*.png.

    python3 tests/jobs_pane.py
"""
import json
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT, fixed_apps  # noqa: E402
from wsession import session  # noqa: E402

SHOTS = ROOT / "tests/out"
SHOTS.mkdir(parents=True, exist_ok=True)
MAKEFILE = r"""all:
	@i=0; while [ ! -e stop ]; do i=$$((i+1)); printf '\033[32m   Compiling\033[0m part %s\n' $$i; sleep 0.5; done
"""
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def wait(f, seconds=10):
    end = time.time() + seconds
    while time.time() < end:
        got = f()
        if got:
            return got
        time.sleep(0.3)
    return f()


with tempfile.TemporaryDirectory(prefix="zoria-jobs-") as work, \
        session("GHOST", extra={"config.crtEffects": False}, env_extra=fixed_apps(work)) as env:
    def ipc(*a):
        return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

    def wtype(*a):                                      # a new keyboard loses its first key: a Shift goes first
        subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", *a], env=env, check=True)

    def shot(tag):
        subprocess.run(["grim", str(SHOTS / f"jobs-{tag}.png")], env=env, check=True)

    def jobs():
        return json.loads(ipc("jobs", "list") or "[]")

    def mine():
        return next((j for j in jobs() if j["project"] == "kaleidoscope"), None)

    def talking():
        j = mine()
        return bool(j and j["selected"] and j["lines"] >= 2 and j["last"].startswith("   Compiling part"))

    time.sleep(4)
    repo = Path(work) / "kaleidoscope"
    (repo / ".git").mkdir(parents=True)
    (repo / "Makefile").write_text(MAKEFILE)
    with open(repo / "log", "wb") as log:
        build = subprocess.Popen(["make"], cwd=repo, env=env, stdout=log, stderr=log)
    try:
        ipc("action", "run", "ui:launcher")
        time.sleep(1.5)
        check(jobs() == [], "nothing is looked for while the view is closed")
        wtype("-d", "40", ">jobs")
        time.sleep(0.6)
        wtype("-k", "Return")
        check(wait(mine) is not None, "a make started outside is listed")
        for _ in range(60):                             # whatever else this computer runs is listed too
            if mine() and mine()["selected"]:
                break
            wtype("-k", "Down")
            time.sleep(0.4)
        check(wait(talking), f"its output is shown, without colour codes ({mine()})")
        before = mine()["lines"]
        shot("build")
        check(wait(lambda: mine()["lines"] > before), "and it goes on by itself")
        # another build starts beside it: what you look at stays
        (Path(work) / "beside/.git").mkdir(parents=True)
        (Path(work) / "beside/Makefile").write_text("all:\n\t@sleep 6\n")
        beside = subprocess.Popen(["make"], cwd=Path(work) / "beside", env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        check(wait(lambda: any(j["project"] == "beside" for j in jobs())), "a newer one is listed")
        time.sleep(1)
        check(mine()["selected"], "and the one you look at stays")
        beside.wait(15)
        wtype("-M", "ctrl", "c", "-m", "ctrl")
        time.sleep(1)
        check(build.poll() is None and mine()["running"], "Ctrl+C does not stop an outside build")
        (repo / "stop").touch()
        build.wait(10)
        check(wait(lambda: mine() and not mine()["running"] and mine()["lines"] > 1), "one that ended stays with its last words while you look")
        shot("ended")
        wtype("-k", "Escape")
        check(wait(lambda: mine() is None), "and goes when the view is closed")
        wtype("-M", "ctrl", "a", "-m", "ctrl", "-d", "40", ">echo from the launcher; sleep 3")
        wtype("-k", "Return")
        check(wait(lambda: any(not j["outside"] and j["running"] and j["last"] == "from the launcher" for j in jobs())),
              "a command typed after > still runs and talks")
        time.sleep(3.5)
        # one you stop yourself is over at once, and no notice calls it a failure
        wtype("-M", "ctrl", "a", "-m", "ctrl", "-d", "40", ">echo to be stopped; sleep 60")
        wtype("-k", "Return")
        here = lambda: next((j for j in jobs() if not j["outside"] and j["last"].startswith(("to be stopped", "^C"))), None)
        check(wait(lambda: here() and here()["running"]), "another one runs")
        ipc("notifs", "clear")
        wtype("-M", "ctrl", "c", "-m", "ctrl")
        check(wait(lambda: here() and not here()["running"]), "Ctrl+C stops it")
        ipc("action", "run", "ui:launcher")
        time.sleep(2)
        check("zoria" not in ipc("notifs", "apps").lower(), f"and nothing says it failed ({ipc('notifs', 'apps')})")
    finally:
        (repo / "stop").touch()
        build.wait(10)

    if shutil.which("tesseract") and shutil.which("magick"):
        def texts():
            return json.loads(ipc("shottext", "list") or "{}")

        pic, blank = Path(work) / "Screenshot 1 & more.png", Path(work) / "Screenshot-blank.png"
        font = subprocess.run(["fc-match", "-f", "%{file}", "sans:scalable=true"], capture_output=True, text=True).stdout
        im = Image.new("RGB", (420, 80), "#101214")
        ImageDraw.Draw(im).text((20, 28), "The gate is open at midnight", font=ImageFont.truetype(font, 15), fill="#dddddd")
        im.save(pic)
        Image.new("RGB", (300, 120), "#204060").save(blank)
        for p in (blank, pic):
            subprocess.run(["notify-send", "-a", "Screenshot", "-i", str(p), "Screenshot saved", str(p)], env=env)
        got = wait(lambda: len(texts()) == 2 and texts(), 20) or texts()
        check(got.get(str(pic)) == "The gate is open at midnight", f"the text in a screenshot is read ({got})")
        check(got.get(str(blank)) == "", "a picture without any has none")
        time.sleep(1)
        shot("text")
    said = Path(env["ZORIA_WORK"]) / "qs2.log"
    said = said.read_text(errors="replace") if said.exists() else ""
    bad = [x for x in said.splitlines() if any(n in x for n in ("JobsPane", "Jobs.qml", "ShotText", "NotificationCard")) and ("WARN" in x or "ERROR" in x)]
    check(not bad, "nothing in the log about them" + ("" if not bad else ": " + bad[0]))
print("jobs and the text in screenshots: all good" if not fails else f"{len(fails)} failed")
sys.exit(1 if fails else 0)
