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
        click(W - 400 + 24 + 75, base + 26 + 26 + 62)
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
