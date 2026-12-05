#!/usr/bin/env python3
"""GLOAM (bin/revish-gloam) plays, lists and shows, in a private labwc session (tests/lsession.py): a video through
libmpv's render API into the window, the music library from the files' tags, an image in the viewer, and a second
start handing its command to the running one. mpv's sound goes nowhere (ao=null), its socket, config and caches are the
session's own; screenshots go to .work/shots/gloam-*.png for a look.

    python3 tests/gloam_play.py
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import session  # noqa: E402
from shots import ROOT  # noqa: E402

SHOTS = ROOT / ".work/shots"
GLOAM = ROOT / "bin/revish-gloam"


def colours(png, box):
    """How many different colours the region shows (a played video is busy, an empty player is one colour)."""
    from PIL import Image
    img = Image.open(png).convert("RGB").crop(box)
    return len(set(img.getdata()))


def main():
    failures = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what)
        if not ok:
            failures.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    built = subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "gloam"], capture_output=True, text=True)
    check(built.returncode == 0 and GLOAM.exists(), "revish-gloam builds" + (": " + built.stderr[-400:] if built.returncode else ""))
    if failures:
        return 1
    with session("ghost") as env:
        work = Path(env["REVISH_WORK"])
        media = work / "media"
        for d in ("Videos", "Music/Band X/Album Y", "Pictures"):
            (media / d).mkdir(parents=True, exist_ok=True)
        ff = ["ffmpeg", "-y", "-loglevel", "error"]
        subprocess.run(ff + ["-f", "lavfi", "-i", "testsrc2=size=640x360:rate=25", "-f", "lavfi", "-i", "sine=f=330",
                             "-t", "20", "-c:v", "libx264", "-pix_fmt", "yuv420p", "-c:a", "aac", str(media / "Videos/clip one.mkv")], check=True)
        for n, (title, length) in enumerate((("First Song", 3), ("Second Song", 2)), 1):
            subprocess.run(ff + ["-f", "lavfi", "-i", f"sine=f={220 * n}:d={length}", "-metadata", f"title={title}", "-metadata", "artist=Band X",
                                 "-metadata", "album=Album Y", "-metadata", f"track={n}", "-metadata", "date=2024",
                                 str(media / f"Music/Band X/Album Y/0{n} song.flac")], check=True)
        subprocess.run(ff + ["-f", "lavfi", "-i", "testsrc2=size=800x600", "-frames:v", "1", str(media / "Pictures/test card.png")], check=True)
        (work / "config/gloam").mkdir(parents=True, exist_ok=True)
        (work / "config/gloam/config.json").write_text(json.dumps({
            "roots": {"video": [str(media / "Videos")], "music": [str(media / "Music")], "image": [str(media / "Pictures")]},
            "mpv_config": False, "resume": False, "mpv_options": ["ao=null"]}))
        app_env = {**env, "TMPDIR": str(work), "XDG_DATA_HOME": str(work / "data"), "XDG_CACHE_HOME": str(work / "cache"),
                   "QT_QPA_PLATFORM": "wayland"}
        log = work / "gloam.out"

        def gloam(*args, wait=0.0):
            subprocess.run([str(GLOAM), *args], env=app_env, timeout=20)
            time.sleep(wait)

        def shot(name):
            path = SHOTS / f"gloam-{name}.png"
            subprocess.run(["grim", str(path)], env=env)
            return path

        app = subprocess.Popen([str(GLOAM), "--open", str(media / "Videos/clip one.mkv")], env=app_env,
                               stdout=open(log, "w"), stderr=subprocess.STDOUT)
        time.sleep(7)
        check(app.poll() is None, "GLOAM is running")
        png = shot("video")
        n = colours(png, (300, 200, 980, 560))
        check(n > 200, f"the video plays inside the window ({n} colours in the picture)")
        time.sleep(1.5)
        later = colours(shot("video-later"), (300, 200, 980, 560))
        check(later > 200, f"and keeps playing ({later} colours)")

        gloam("--tab", "music", wait=5)
        png = shot("music")
        db = {}
        try:
            db = json.loads((work / "cache/gloam/music.json").read_text())
        except (OSError, ValueError):
            pass
        tracks = sorted((v["track"], v["title"], v["artist"], v["album"], v["year"]) for k, v in db.items() if k != "_v")
        check(tracks == [(1, "First Song", "Band X", "Album Y", "2024"), (2, "Second Song", "Band X", "Album Y", "2024")],
              f"the music library reads the tags ({tracks})")

        gloam("--open", str(media / "Pictures/test card.png"), wait=3)
        n = colours(shot("image"), (300, 200, 980, 560))
        check(n > 50, f"the image viewer shows the picture ({n} colours)")

        gloam("--search", "", wait=2)
        shot("search")
        gloam("--quit", wait=3)
        try:
            app.wait(10)
        except subprocess.TimeoutExpired:
            app.kill()
        check(app.returncode == 0, f"--quit ends it cleanly (exit {app.returncode})")
        text = log.read_text(errors="replace") + (work / "config/gloam/gloam.log").read_text(errors="replace") \
            if (work / "config/gloam/gloam.log").exists() else log.read_text(errors="replace")
        bad = [l for l in text.splitlines() if "render context failed" in l or "failed to start" in l or "Segmentation" in l]
        check(not bad, "no mpv or render errors" + (": " + bad[0] if bad else ""))
        check("gloam: mpv ready" in text, "libmpv started")
    print("gloam play: " + ("all good" if not failures else f"{len(failures)} failed"))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
