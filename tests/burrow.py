"""The rabbit and its burrow (ROADMAP 209; modules/desktop/DesktopHare.qml, Burrow.qml) in a private Wayfire session: a
click on the rabbit opens it, a name typed there is a setting, a week away is one room, and hiding it ends it all.

    python3 tests/burrow.py
"""
import json
import re
import subprocess
import sys
import time
from datetime import date, timedelta
from pathlib import Path

from PIL import Image, ImageChops

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from shots import ROOT  # noqa: E402
from wsession import session  # noqa: E402

SHOTS = ROOT / ".work/shots"
failures = []
TALL = 326          # the burrow with the way in above it (Burrow.qml: deep + sky)


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures.append(what)


def main():
    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("GHOST", plugins_extra=("stipc",)) as env:
        def call(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

        def state():
            try:
                return json.loads(call("rabbit", "state") or "{}")
            except ValueError:
                return {}

        def wait(pred, secs=10):
            t0 = time.time()
            while time.time() - t0 < secs:
                if pred():
                    return True
                time.sleep(0.15)
            return pred()

        def click(x, y):
            wl.wayfire_call(env, "stipc/move_cursor", {"x": int(x), "y": int(y)})
            time.sleep(0.15)
            wl.wayfire_call(env, "stipc/feed_button", {"combo": "BTN_LEFT", "mode": "full"})

        def to(x, y):
            wl.wayfire_call(env, "stipc/move_cursor", {"x": int(x), "y": int(y)})

        def button(mode, which="BTN_LEFT"):
            wl.wayfire_call(env, "stipc/feed_button", {"combo": which, "mode": mode})

        def path(a, b, steps=12, pause=.02):
            for i in range(steps + 1):
                to(a[0] + (b[0] - a[0]) * i / steps, a[1] + (b[1] - a[1]) * i / steps)
                time.sleep(pause)

        def stroke(x, y, until):              # slowly to and fro over it, no button down
            for _ in range(5):
                path((x - 22, y), (x + 22, y), 10, .025)
                path((x + 22, y), (x - 22, y), 10, .025)
                if until():
                    return True
            return until()

        def picture(name):
            time.sleep(0.7)
            subprocess.run(["grim", str(SHOTS / name)], env=env)

        def on(v):
            call("action", "setting", "config.desktopHare", "true" if v else "false")

        out = wl.wayfire_call(env, "window-rules/list-outputs")[0]["geometry"]
        W, H = out["width"], out["height"]
        wait(lambda: call("lock", "state") != "", 20)
        time.sleep(2)
        check(state() == {}, "it is off until you switch it on")
        on(True)
        check(wait(lambda: state().get("day") == 1), f"switched on, it is there ({state()})")
        time.sleep(1)
        picture("burrow-out.png")

        # the first look: a real click on the rabbit, then its name
        def poke():
            x, up = state()["at"]
            click(x, H - up)
        for _ in range(4):
            poke()
            if wait(lambda: state().get("open"), 1.5):
                break
        check(state().get("open") is True, "a click on the rabbit opens the burrow")
        check(state().get("naming") is True, "and it asks for a name, the first day")
        picture("burrow-first.png")
        click(W - 400 + 90, H - state()["under"] - TALL + 26 + 72)
        time.sleep(0.3)
        subprocess.run(["wtype", "-k", "Shift_L", "-s", "300", "Żółty Łoś"], env=env)      # the first key of a wtype call is lost
        subprocess.run(["wtype", "-k", "Return", "-k", "Return"], env=env)
        check(wait(lambda: state().get("name") == "Żółty Łoś"), f"the name typed there is kept ({state().get('name')!r})")
        check(call("action", "get", "config.hareName") == json.dumps("Żółty Łoś", ensure_ascii=False), "as a setting, so Settings shows it too")
        check(state().get("naming") is False, "and it is asked once")
        if state().get("asleep"):
            call("rabbit", "act", "wake")
        bond = state()["bond"]
        picture("burrow-named.png")
        click(W - 400 + 38, H - state()["under"] - TALL + 26 + 117)         # GIVE, by its button
        wait(lambda: state()["bond"] == bond + 1, 3)
        s = state()
        check(s["bond"] == bond + 1 and s["wish"] == -1 and len(s["rooms"][-1]["finds"]) == 1, f"what you give it lies in today's room ({s['rooms'][-1]})")
        # what the day leaves: a screenshot's notice a strip of film (one that failed: nothing), many notices a stamp
        def notice(*a):
            subprocess.run(["gdbus", "call", "--session", "-d", "org.freedesktop.Notifications", "-o", "/org/freedesktop/Notifications",
                            "-m", "org.freedesktop.Notifications.Notify", *a, "[]", "{}", "1000"], env=env, capture_output=True, timeout=10)
        finds = lambda: state()["rooms"][-1]["finds"]
        notice("Screenshot", "0", "", "Screenshot failed", "")
        time.sleep(0.5)
        check("film" not in finds(), "a screenshot that failed leaves nothing")
        notice("Screenshot", "0", str(SHOTS / "burrow-out.png"), "Screenshot saved", "")
        check(wait(lambda: "film" in finds(), 4), f"one that was made leaves a strip of film ({finds()})")
        for i in range(15):
            notice("Someone", "0", "", f"Message {i}", "hello")
        check(wait(lambda: "stamp" in finds(), 5), f"a day of messages leaves a stamp ({finds()}, {state().get('notices')} notices)")
        saved = next(Path(env["XDG_STATE_HOME"]).rglob("hare.json")).read_text()
        check("Someone" not in saved and "Message" not in saved and "png" not in saved, "and only the kind of thing is kept")

        # the wardrobe, by its own buttons
        check(state()["worn"]["head"] in ("nothing", "nightcap", "glasses"), f"it dresses itself ({state()['worn']})")
        base = H - state()["under"] - TALL
        click(W - 400 + 24 + 85, base + TALL - 25)
        time.sleep(0.4)
        picture("burrow-wardrobe.png")
        click(W - 400 + 24 + 75, base + 26 + 26 + 55)
        check(wait(lambda: state()["worn"]["head"] == "hat", 3), f"a hat, from its wardrobe ({state()['worn']})")
        call("action", "setting", "config.hareBody", '"scarf"')
        picture("burrow-hat.png")
        click(W - 400 + 24 + 12, base + TALL - 25)

        call("action", "setting", "config.hareSide", '"left"')
        picture("burrow-left.png")
        call("action", "setting", "config.hareSide", '"right"')

        # hidden: nothing of it runs; its save stays, and a week later it has dug on
        on(False)
        check(wait(lambda: state() == {}), "hidden, it is gone with its burrow")
        save = next(Path(env["XDG_STATE_HOME"]).rglob("hare.json"))
        kept = json.loads(save.read_text())
        kept["rooms"] = [{"n": i, "day": str(date.today() - timedelta(days=12 - i)), "away": 0, "finds": f}
                         for i, f in enumerate([["shell"], ["note", "tape"], ["mushroom", "carrot"], ["key", "wool", "stone"], ["acorn"], ["feather", "note", "light"]])]
        kept["born"] = (time.time() - 12 * 86400) * 1000
        kept["answered"] = 0
        save.write_text(json.dumps(kept))
        on(True)
        check(wait(lambda: len(state().get("rooms", [])) == 8), f"back after a week: one room for the time away, one for today ({[r['away'] for r in state().get('rooms', [])]})")
        check(state()["name"] == "Żółty Łoś" and state()["day"] == 13, "with its name, and its days counted on")
        call("rabbit", "toggle")
        check(wait(lambda: state().get("open")), "the burrow opens for a key as well")
        time.sleep(0.5)
        picture("burrow.png")
        call("rabbit", "act", "play")
        time.sleep(0.4)
        picture("burrow-play.png")
        # its own life: it comes to the room you click, and carries what you gave it to its nest
        if state()["asleep"]:
            call("rabbit", "act", "wake")
        base = H - state()["under"] - TALL
        click(W - 400 - 300 - 115, base + 26 + 100)
        check(wait(lambda: state()["room"] == 1, 12), f"a click on a room calls it there (it is in {state()['room']})")
        picture("burrow-room.png")
        call("rabbit", "act", "play")
        check(wait(lambda: state()["room"] == 0, 12), "and to play it comes home")
        call("rabbit", "toggle")
        check(wait(lambda: state().get("open") is False), "and closes")

        # a hand on it: stroked, picked up and put down, called
        call("action", "setting", "config.hareHead", '"crown"')
        call("action", "setting", "config.hareBody", '"cloak"')
        call("action", "setting", "config.hareDye", '"green"')
        to(W / 2, H / 3)
        time.sleep(1)
        x, up = state()["at"]
        check(stroke(x, H - up, lambda: state()["pose"] == "stroke"), f"stroked with the pointer, it likes it ({state()['pose']})")
        picture("burrow-stroke.png")
        check(state()["open"] is False, "and nothing opens")
        x, up = state()["at"]
        to(x, H - up)
        seen = SHOTS / "burrow-corner"        # the screen's top left corner while it is picked up: it once flashed there
        seen.mkdir(exist_ok=True)
        for old in seen.glob("corner-*.png"):
            old.unlink()
        watch = subprocess.Popen(["sh", "-c", 'i=0; while [ $i -lt 60 ]; do grim -l 0 -g "0,40 170x150" "$0/corner-$i.png"; i=$((i+1)); done', str(seen)], env=env)
        time.sleep(.3)
        button("press")
        time.sleep(.15)
        path((x, H - up), (x - 30, H - up - 30), 6)
        check(wait(lambda: state()["held"], 3), "dragged, it is in your hand")
        time.sleep(.4)                        # the surface it flies on is on the screen by then
        check(state().get("flying"), "on a surface of its own")
        path((x - 30, H - up - 30), (W * .3, H * .4), 20)
        time.sleep(.3)
        picture("burrow-held.png")
        button("release")
        check(wait(lambda: not state()["held"], 4), "let go, it falls to the floor")
        s = state()
        check(abs(s["at"][0] - W * .3) < 70 and s["open"] is False, f"there, and that was no click ({s['at']}, let go at {W * .3:.0f})")
        check(0 <= s["home"] <= 1, f"it keeps the place ({s['home']:.2f})")
        watch.wait(20)
        pictures = [Image.open(p).convert("RGB") for p in sorted(seen.glob("corner-*.png"), key=lambda p: int(p.stem[7:]))]
        odd = [i for i, p in enumerate(pictures) if max(b for _, b in ImageChops.difference(p, pictures[0]).getextrema()) > 40]
        check(len(pictures) == 60 and not odd, f"and it never shows in the screen's corner ({len(pictures)} pictures, odd: {odd[:8]})")
        picture("burrow-dropped.png")
        to(W * .6, H * .7)
        time.sleep(.2)
        for _ in range(2):
            button("full")
            time.sleep(.08)
        check(wait(lambda: abs(state()["at"][0] - W * .6) < 30, 15), f"a double click on the bare desktop calls it there ({state()['at']}, called to {W * .6:.0f})")
        check(state()["open"] is False, "and only calls it")
        picture("burrow-called.png")
        # called away again and stopped halfway, by reduced motion: it once asked itself in a circle (the log, at the end)
        to(W * .3, H * .7)
        time.sleep(.2)
        for _ in range(2):
            button("full")
            time.sleep(.08)
        wait(lambda: state()["at"][0] < W * .55, 6)
        call("action", "setting", "config.reducedMotion", "true")
        time.sleep(.6)
        check(state()["at"][0] > W * .33, f"stopped on its way, it stays where it is ({state()['at']})")
        call("action", "setting", "config.reducedMotion", "false")

        # in the burrow: the ball, thrown and brought back, and hide and seek
        call("rabbit", "toggle")
        check(wait(lambda: state().get("open")), "the burrow opens again")
        time.sleep(1)
        if state()["asleep"]:
            call("rabbit", "act", "wake")
            time.sleep(3)
        wait(lambda: state()["room"] == 0 and state()["pose"] == "rest", 10)
        base = H - state()["under"] - TALL
        bx, by = state()["ball"]
        by += base
        picture("burrow-ball.png")
        bond = state()["bond"]
        to(bx, by)
        time.sleep(.1)
        button("press")
        path((bx, by), (bx - 40, by - 30), 5, .02)
        path((bx - 40, by - 30), (bx - 150, by - 50), 4, .016)
        button("release")
        time.sleep(.5)
        picture("burrow-thrown.png")
        check(wait(lambda: state()["bond"] == bond + 1, 25), f"it fetches the ball you throw ({state()['ball']}, room {state()['room']}, bond {bond} to {state()['bond']})")
        check(wait(lambda: abs(state()["ball"][0] - bx) < 3, 5), "and the ball lies where it lay")
        wait(lambda: state()["room"] == 0 and state()["pose"] == "rest", 8)
        call("rabbit", "act", "hide")
        check(wait(lambda: state()["hiding"] >= 0, 5), "asked to, it hides")
        time.sleep(1)
        picture("burrow-hide.png")
        at, bond = state()["hiding"], state()["bond"]
        middle = lambda i: W - 400 - (150 if i == 0 else 300 + (i - .5) * 230)
        high = lambda i: base + 26 + (140 if i == 0 else [112, 176, 108, 170][state()["rooms"][-1 - i]["n"] % 4])
        wrong = 1 if at == 0 else 0
        click(middle(wrong), high(wrong))
        check(wait(lambda: state()["word"] == "not in there", 3) and state()["hiding"] == at, f"it is not in the wrong room ({state()['word']!r})")
        picture("burrow-seek.png")
        click(middle(at), high(at))
        check(wait(lambda: state()["hiding"] == -1 and state()["bond"] == bond + 1, 3), f"and it jumps out where it was ({state()['word']!r})")
        picture("burrow-found.png")
        call("rabbit", "toggle")
        wait(lambda: state().get("open") is False)

        # you are back
        call("action", "setting", "config.hareDresses", "true")
        call("rabbit", "act", "back")
        check(wait(lambda: state()["pose"] == "greet", 3), "you are back: it comes out to greet you")
        for i in range(4):
            time.sleep(0.45)
            subprocess.run(["grim", str(SHOTS / f"burrow-greet{i}.png")], env=env)
        check(wait(lambda: state()["pose"] != "greet", 6), "and goes about its day")

        # what it costs while it is hidden: nothing of the shell's time for it
        on(False)
    log = (SHOTS / "wsession.log").read_text(errors="replace")
    bad = [l for l in log.splitlines() if re.search(r"\b(WARN|ERROR)\b", l) and re.search(r"[Hh]are|[Bb]urrow", l)]
    check(not bad, "no warnings from the rabbit" + "".join("\n      " + l[:200] for l in bad[:6]))
    print("burrow: " + ("all good" if not failures else f"{len(failures)} failed"))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
