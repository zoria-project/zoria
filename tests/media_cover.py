#!/usr/bin/env python3
"""TAPEDECK's COLOR / MONO switch (ROADMAP 48), in a private labwc session; nothing reaches your desktop or sound card.

    python3 tests/media_cover.py

A stub player plays a file with a strongly coloured picture beside it. TAPEDECK shows the cover in colour; switched to
MONO the colour goes at once, the next track's cover comes up without colour too, and COLOR brings it back.
"""
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402

SHOTS = ROOT / "tests/out"


def main():
    from PIL import Image
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("STANDARD") as env:
        work = Path(env["REVISH_WORK"])

        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def panel(*a):
            """TAPEDECK runs as a process of its own (a hosted panel): the call goes to that one"""
            for d in Path("/proc").iterdir():
                try:
                    if d.name.isdigit() and b"REVISH_APP=media" in (d / "environ").read_bytes().split(b"\0") \
                            and ("XDG_RUNTIME_DIR=" + env["XDG_RUNTIME_DIR"]).encode() in (d / "environ").read_bytes().split(b"\0"):
                        r = subprocess.run(["qs", "ipc", "--pid", d.name, "call", *a], env=env, capture_output=True, text=True, timeout=30)
                        return (r.stdout + r.stderr).strip()
                except OSError:
                    pass
            return "no panel process"

        def track(name, colour):
            d = work / name
            d.mkdir()
            subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "sine=frequency=330:duration=30", "-y", str(d / "song.flac")], check=True)
            subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", f"color=c={colour}:s=300x300", "-frames:v", "1", "-y", str(d / "folder.jpg")], check=True)
            return d / "song.flac"

        def vivid(name, want):
            """how many pixels of the screen are strongly of this colour ('r' or 'b')"""
            p = SHOTS / f"cover-{name}.png"
            subprocess.run(["grim", str(p)], env=env, check=True)
            img = Image.open(p).convert("RGB")
            img.thumbnail((640, 640))
            n = 0
            for r, g, b in img.getdata():
                if want == "r" and r > 170 and g < 70 and b < 70:
                    n += 1
                elif want == "b" and b > 170 and r < 70 and g < 90:
                    n += 1
            return n

        def play(song, title):
            stub = subprocess.Popen([sys.executable, str(ROOT / "tests/mpris_stub.py"), str(song), title], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            end = time.time() + 20
            while time.time() < end and "folder.jpg" not in ipc("media", "state"):
                time.sleep(0.5)
            time.sleep(2.0)
            return stub

        time.sleep(5)
        red, blue = track("one", "0xff1010"), track("two", "0x1020ff")
        stub = play(red, "Red song")
        bare = vivid("closed", "r")
        ipc("media", "toggle")
        time.sleep(2.5)
        colour = vivid("color", "r")
        check(colour > bare + 300, f"TAPEDECK shows the cover in its colours ({bare} -> {colour} vivid pixels)")
        img = Image.open(SHOTS / "cover-color.png").convert("RGB")
        w, h = img.size
        box = img.crop((0, 0, w * 3 // 5, h * 7 // 10))
        reds = [(x, y) for x in range(0, box.width, 4) for y in range(0, box.height, 4) if box.getpixel((x, y))[0] > 170 and box.getpixel((x, y))[1] < 70]
        x0, x1, y0, y1 = min(p[0] for p in reds), max(p[0] for p in reds), min(p[1] for p in reds), max(p[1] for p in reds)
        holes = sum(1 for x in range(x0 + 8, x1 - 8, 4) for y in range(y0 + 8, y1 - 8, 4) if not (box.getpixel((x, y))[0] > 170 and box.getpixel((x, y))[1] < 70))
        check(holes == 0, f"with nothing drawn over it (the 'no cover' sign is for no cover: {holes} points of another colour)")
        said = panel("app", "cover", "mono")
        check(said == "mono", f"switched to MONO ({said!r})")
        time.sleep(1.5)
        mono = vivid("mono", "r")
        check(mono <= bare + 20, f"the colour is gone at once ({mono})")
        stub.terminate()
        stub.wait(10)
        time.sleep(1.5)
        stub = play(blue, "Blue song")
        nxt = vivid("mono-next", "b")
        check(nxt <= 20, f"the next track's cover comes up without colour as well ({nxt})")
        check(panel("app", "cover", "color") == "color", "switched back to COLOR")
        time.sleep(1.5)
        back = vivid("color-next", "b")
        check(back > 300, f"and the colour is back ({back})")
        stub.terminate()
    print("media cover: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
