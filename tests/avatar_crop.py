#!/usr/bin/env python3
"""Choosing your picture goes through a crop (ROADMAP 44; the user, 2026-12-10: the crop when the picture is chosen from
the launcher, CONTROL and Settings), in a private labwc session. A picture is offered (as the file dialog would), the
crop opens on it, the keyboard moves and sizes it, Enter keeps the framed square as the shell's own 1024 px copy, and
the original is not touched; Escape on a second offer leaves the kept picture as it was.

    python3 tests/avatar_crop.py
"""
import hashlib
import json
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
    with session("VESPER") as env:
        work = Path(env["ZORIA_WORK"])

        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def state():
            try:
                return json.loads(ipc("avatarState") or "{}")
            except ValueError:
                return {}

        def press(*keys):
            args = ["wtype", "-k", "Shift_L", "-s", "300"]          # the first key of a wtype call is lost
            for k in keys:
                args += ["-k", k, "-s", "120"]
            subprocess.run(args, env=env, capture_output=True)

        time.sleep(5)
        # a wide picture: red on the left third, green in the middle, blue on the right
        pic = work / "wide.png"
        subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "color=c=red:s=300x300", "-f", "lavfi", "-i", "color=c=lime:s=300x300", "-f", "lavfi",
                        "-i", "color=c=blue:s=300x300", "-filter_complex", "hstack=inputs=3", "-frames:v", "1", "-y", str(pic)], check=True)
        before = hashlib.sha256(pic.read_bytes()).hexdigest()
        check(state().get("cropping") is False, "nothing is being framed to start with")
        ipc("avatarOffer", str(pic))
        time.sleep(2.5)
        s = state()
        check(s.get("cropping") and (s.get("width"), s.get("height")) == (900, 300), f"a chosen picture opens the crop, at its real size ({s.get('width')} x {s.get('height')})")
        check(s.get("chosen") is False, "and nothing is kept before you say so")
        subprocess.run(["grim", str(SHOTS / "avatar-crop.png")], env=env)

        press("Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right",
              "Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right",
              "Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right", "Right", "Return")
        for _ in range(24):                                    # cut and kept by another program: give it time on a busy machine
            if state().get("chosen") and not state().get("cropping"):
                break
            time.sleep(0.5)
        s = state()
        kept = Path(s.get("path", ""))
        check(not s.get("cropping") and s.get("chosen") and kept.name.startswith("avatar-") and kept.suffix == ".png", f"Enter keeps the framed square ({kept.name})")
        if kept.is_file():
            img = Image.open(kept).convert("RGB")
            check(img.size == (1024, 1024), f"as a square of the shell's own ({img.size[0]} x {img.size[1]})")
            r, g, b = img.getpixel((256, 256))
            check(b > 200 and r < 60 and g < 60, f"it is the part that was moved to: the picture's right end ({r}, {g}, {b})")
        check(hashlib.sha256(pic.read_bytes()).hexdigest() == before, "the original file is not changed")
        check(str(kept.parent).startswith(str(work)), "the copy is in the shell's state folder")

        ipc("avatarOffer", str(pic))
        for _ in range(16):                                    # the picture's size is asked for first: give it a moment
            if state().get("cropping"):
                break
            time.sleep(0.5)
        check(state().get("cropping"), "a second picture opens the crop again")
        press("Escape")
        time.sleep(1.5)
        s = state()
        check(not s.get("cropping") and s.get("path") == str(kept), "Escape leaves the picture that was kept")

        (work / "notes.txt").write_text("not a picture")
        ipc("avatarOffer", str(work / "notes.txt"))
        time.sleep(1.5)
        s = state()
        check(not s.get("cropping") and s.get("path") == str(kept) and "not a picture" in s.get("status", ""), f"a file that is no picture is refused and said so ({s.get('status')!r})")
    print("avatar crop: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
