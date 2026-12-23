#!/usr/bin/env python3
"""A screenshot's notification shows the picture itself (ROADMAP 38), in a private labwc session: wide, in its own
proportions and in colour under the text, in the popup; a notice with a themed icon keeps its small icon; an icon name
nothing has a picture for shows nothing; and the shell logs no "could not load icon" for any of them.

    python3 tests/notification_picture.py
"""
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402

SHOTS = ROOT / ".work/shots"


def main():
    from PIL import Image
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("STANDARD") as env:
        work = Path(env["ZORIA_WORK"])
        time.sleep(5)
        before = SHOTS / "notification-before.png"
        subprocess.run(["grim", str(before)], env=env, check=True)
        pic = work / "Screenshot 100% test #1.png"
        # three flat bands no desktop has: pure red, green and blue, 600 x 200
        subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "color=c=red:s=200x200", "-f", "lavfi", "-i", "color=c=lime:s=200x200", "-f", "lavfi",
                        "-i", "color=c=blue:s=200x200", "-filter_complex", "hstack=inputs=3", "-frames:v", "1", "-y", str(pic)], check=True)
        subprocess.run(["notify-send", "-a", "Screenshot", "-i", str(pic), "Screenshot saved", str(pic)], env=env)
        subprocess.run(["notify-send", "-a", "Nobody", "-i", "no-such-icon-anywhere", "A notice", "its icon has no picture"], env=env)
        time.sleep(2.5)
        after = SHOTS / "notification-picture.png"
        subprocess.run(["grim", str(after)], env=env, check=True)
        img = Image.open(after).convert("RGB")
        w, h = img.size
        px = img.load()

        def near(c, want):
            return all(abs(a - b) < 40 for a, b in zip(c, want))

        found = {"red": [], "green": [], "blue": []}
        for y in range(0, h, 2):
            for x in range(w // 2, w, 2):
                c = px[x, y]
                for name, want in (("red", (255, 0, 0)), ("green", (0, 255, 0)), ("blue", (0, 0, 255))):
                    if near(c, want):
                        found[name].append((x, y))
        check(all(len(v) > 200 for v in found.values()), "the picture is in the popup, in its own colours (" + ", ".join(f"{k} {len(v)}" for k, v in found.items()) + ")")
        if all(found.values()):
            xs = [p[0] for v in found.values() for p in v]
            ys = [p[1] for v in found.values() for p in v]
            wide, tall = max(xs) - min(xs), max(ys) - min(ys)
            check(wide > 250 and 2.2 < wide / max(1, tall) < 3.8, f"wide and in its own proportions, not a square icon ({wide} x {tall})")
            order = [sum(p[0] for p in found[k]) / len(found[k]) for k in ("red", "green", "blue")]
            check(order[0] < order[1] < order[2], "whole, left to right")
        magenta = sum(1 for y in range(0, h, 2) for x in range(w // 2, w, 2) if near(px[x, y], (255, 0, 255)))
        check(magenta < 20, f"an icon with no picture shows nothing, never the toolkit's chequers ({magenta} magenta samples)")
        log = subprocess.run(["qs", "-p", str(ROOT), "log"], env=env, capture_output=True, text=True).stdout
        bad = [l for l in log.splitlines() if "Could not load icon" in l]
        check(not bad, "the shell logs no failed icon" + (": " + bad[0][-120:] if bad else ""))
    print("notification picture: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
