#!/usr/bin/env python3
"""The showcase GIFs (ROADMAP 11 of the release list): short loops for the README and the release page, recorded in
private headless sessions at 1280x720, so they can be made again after any change. Not part of the test run.

    python3 tests/showcase.py                 every scene
    python3 tests/showcase.py presets launcher one or more scenes: presets, launcher, scanner

The GIFs land in .work/showcase/<scene>.gif (never committed from there: they go in front of the user first). A scene
is either stills (grim, one per state, each held a while) or a clip (wf-recorder) turned into a GIF with ffmpeg's
palettegen and paletteuse. Each session is a private nested Hyprland (tests/hsession.py), one at a time, with the fixed
applications of the screenshot tests and the preset's own desktop picture.
"""
import argparse
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(HERE))
from hsession import session, wait_for_shell  # noqa: E402
from shots import fixed_apps  # noqa: E402

OUT = ROOT / ".work/showcase"
WIDTH = 800                       # the GIF's width: 1280 frames scaled down
FPS = 25                          # GIF delays are in hundredths of a second: 25 is exact (4/100), and smooth
# the person in the pictures: the ZORIA hare as the picture, "Bunny" as the name (the user, 2026-12-19); never the
# account that records them
QUIET = {"config.screensaverMinutes": 0, "config.avatar": str(ROOT / "assets/brand/zoria-project-512.png")}


def ipc(env, *args):
    return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *args], env=env, capture_output=True, text=True)


def action(env, name):
    ipc(env, "action", "run", name)


def keys(env, text):
    # the first key of a wtype call is lost, so a harmless Shift goes first (as in tests/shots.py)
    subprocess.run(["wtype", "-k", "Shift_L", "-s", "120", text], env=env, capture_output=True)


def grab(env, path):
    for _ in range(6):                                  # a frame grabbed before the first paint is all black
        subprocess.run(["grim", str(path)], env=env, check=True)
        if path.stat().st_size > 20000:
            return
        time.sleep(1)


class Clip:
    """wf-recorder on the session's output, from start until the block ends."""

    def __init__(self, env, path):
        self.env, self.path = env, path

    def __enter__(self):
        self.p = subprocess.Popen(["wf-recorder", "-y", "-f", str(self.path), "-r", "30", "-c", "libx264", "-p", "crf=14", "-p", "preset=veryfast"],
                                  env=self.env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(0.8)                                 # it starts writing a moment after it is started
        return self

    def __exit__(self, *exc):
        self.p.send_signal(signal.SIGINT)
        try:
            self.p.wait(15)
        except subprocess.TimeoutExpired:
            self.p.kill()


def gif_from_video(video, gif, fps=FPS, width=WIDTH):
    """The clip through palettegen and paletteuse; the clip is kept beside the GIF (<scene>.mp4) to make it again."""
    if Path(video) != gif.with_suffix(".mp4"):
        shutil.copy(video, gif.with_suffix(".mp4"))
    palette = f"fps={fps},scale={width}:-1:flags=lanczos,split[a][b];[a]palettegen=stats_mode=diff[p];[b][p]paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle"
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", str(video), "-vf", palette, "-loop", "0", str(gif)], check=True)


def gif_from_stills(frames, hold, gif, fade=0.4):
    """Stills held `hold` seconds each, one dissolving into the next over `fade` seconds and the last back into the
    first, so the loop has no seam (the frames are kept beside the GIF, so it can be made again without recording)."""
    keep = gif.with_suffix("")
    keep.mkdir(parents=True, exist_ok=True)
    frames = [Path(shutil.copy(f, keep / f.name)) for f in frames]
    frames = frames + frames[:1]
    seg = hold + fade
    args = []
    for f in frames:
        args += ["-loop", "1", "-t", f"{seg + fade:.2f}", "-framerate", str(FPS), "-i", str(f)]
    chain, last = [], "[0:v]"
    for n in range(1, len(frames)):
        out = f"[x{n}]"
        chain.append(f"{last}[{n}:v]xfade=transition=fade:duration={fade}:offset={n * seg:.2f}{out}")
        last = out
    end = (len(frames) - 1) * seg
    chain.append(f"{last}trim=duration={end:.2f},fps={FPS},scale={WIDTH}:-1:flags=lanczos,split[a][b];[a]palettegen=stats_mode=diff[p];"
                 f"[b][p]paletteuse=dither=bayer:bayer_scale=4")
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", *args, "-filter_complex", ";".join(chain), "-loop", "0", str(gif)], check=True)


def joined(videos, out):
    listing = out.with_suffix(".txt")
    listing.write_text("".join(f"file '{v}'\n" for v in videos))
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-f", "concat", "-safe", "0", "-i", str(listing), "-c", "copy", str(out)], check=True)
    return out


def private(preset, work):
    return session(preset, extra=QUIET, env_extra={**fixed_apps(work), "USER": "bunny", "LOGNAME": "bunny"})


def dispatch(env, lua, *classic):
    subprocess.run(["sh", str(ROOT / "scripts/hypr-dispatch.sh"), lua, *classic], env=env, capture_output=True)


def term(env, text):
    """A terminal with something made up in it: never top, ps or fastfetch, which would show the machine itself."""
    return subprocess.Popen(["foot", "-e", "sh", "-c", f"printf '{text}'; exec sleep 600"], env=env, stdout=subprocess.DEVNULL,
                            stderr=subprocess.DEVNULL)


# ---------------------------------------------------------------------------------------------------------- the scenes
FAMILIES = ["STANDARD", "VESPER", "PORCELAIN", "CIRRUS", "HALCYON", "GHOST", "REDLINE", "SLAB WORKSPACE", "WONDERLAND",
            "STARGLASS", "MIASMA", "DAWNWATCH"]


def presets(work):
    """A preset switch across the families: one session, each preset applied in turn, its desktop held 0.6 s."""
    frames = []
    with private("STANDARD", work) as env:
        time.sleep(3)
        for n, name in enumerate(FAMILIES):
            if n:
                ipc(env, "action", "preset", name)
                time.sleep(2)
                wait_for_shell(env)
                time.sleep(2.5)                         # the desktop picture and the bar settle
            frame = work / f"preset-{n:02d}.png"
            grab(env, frame)
            frames.append(frame)
    gif_from_stills(frames, 0.9, OUT / "presets.gif")


def launcher(work):
    """The launcher and CONTROL in three presets: open, type, close; CONTROL open and closed."""
    clips = []
    for n, name in enumerate(["STANDARD", "PORCELAIN", "DAWNWATCH"]):       # no rain: a GIF of rain is mostly noise
        with private(name, work / f"l{n}") as env:
            time.sleep(3)
            clip = work / f"launcher-{n}.mp4"
            with Clip(env, clip):
                action(env, "ui:launcher")
                time.sleep(0.8)
                keys(env, "fi")
                time.sleep(1.1)
                action(env, "ui:launcher")
                time.sleep(0.3)
                action(env, "ui:control")
                time.sleep(1.5)
                action(env, "ui:control")
                time.sleep(0.4)
            clips.append(clip)
    gif_from_video(joined(clips, work / "launcher.mp4"), OUT / "launcher.gif")


def scanner(work):
    """The window scanner (Super+I) over two terminals, in GHOST. What runs in them is made up for the picture: never
    top or ps, which would show the machine's own processes (2026-12-19: the first take did)."""
    with private("GHOST", work) as env:
        time.sleep(3)
        terms = [subprocess.Popen(["foot", "-e", "sh", "-c", cmd], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                 for cmd in ("printf 'building zoria...\\n'; while :; do :; done",
                             "printf 'notes.txt\\n'; exec sleep 600")]
        time.sleep(4)
        clip = work / "scanner.mp4"
        try:
            with Clip(env, clip):
                time.sleep(0.8)
                action(env, "ui:scanner")
                time.sleep(3.5)
                action(env, "ui:scanner")
                time.sleep(0.8)
        finally:
            for t in terms:
                t.terminate()
    gif_from_video(clip, OUT / "scanner.gif")


def tour(work):
    """What the desktop does, in one loop, with nothing of the machine's own in it: the launcher, the desktops as a grid,
    a notification, a timer in HOURGLASS, the menu for everything, CONTROL, the shortcut sheet, the session screen; it
    ends where it began. Never CART or SONAR here: in a test session they read this machine's games, music and
    connections (2026-12-19)."""
    def press(*names):
        for n in names:
            subprocess.run(["wtype", "-k", n], env=env, capture_output=True)
            time.sleep(0.35)

    with private("CIRRUS", work) as env:              # a still desktop picture: STANDARD's blinking racks made 16 MB
        time.sleep(3)
        clip = work / "tour.mp4"
        with Clip(env, clip):
            time.sleep(0.8)
            action(env, "ui:launcher")
            time.sleep(0.7)
            keys(env, "fi")
            time.sleep(1.1)
            action(env, "ui:launcher")
            time.sleep(0.4)
            action(env, "ui:grid")
            time.sleep(1.4)
            action(env, "ui:grid")
            time.sleep(0.4)
            subprocess.run(["notify-send", "-a", "HOURGLASS", "Tea is ready", "The four minutes are up"], env=env, capture_output=True)
            time.sleep(1.4)
            ipc(env, "timer", "start", "25m")
            ipc(env, "panel", "open", "timer")
            time.sleep(2.4)                             # HOURGLASS is a window of its own: it takes a moment
            ipc(env, "panel", "close", "timer")
            time.sleep(0.4)
            action(env, "ui:menu")
            time.sleep(1.4)
            action(env, "ui:menu")
            press("Escape")
            time.sleep(0.3)
            action(env, "ui:control")
            time.sleep(1.6)
            action(env, "ui:control")
            time.sleep(0.4)
            action(env, "ui:help")
            time.sleep(1.3)
            action(env, "ui:help")
            press("Escape")
            time.sleep(0.3)
            action(env, "ui:session")
            time.sleep(1.4)
            action(env, "ui:session")
            press("Escape")
            time.sleep(1.0)
    gif_from_video(clip, OUT / "tour.gif")


def weles(work):
    """Code in WELES for fun (the user, 2026-12-19): P = NP, proved; then the wheel menu on its window (the scanner's
    "hud" window menu). WELES gets a home of its own in the scratch folder: none of the machine's settings or recent
    files."""
    proj, home = work / "proof", work / "home"
    proj.mkdir(parents=True)
    home.mkdir()
    (proj / "proof.c").write_text("")
    code = ("#include <stdbool.h>\n\n// P = NP, finally\nbool p_equals_np(void)\n{\n"
            "return true; // panic sell everything its over")             # WELES closes the brace itself
    with private("GHOST", work) as env:
        time.sleep(3)
        wenv = {**env, "HOME": str(home), "XDG_CONFIG_HOME": str(home / ".config"), "XDG_DATA_HOME": str(home / ".local/share")}
        editor = subprocess.Popen([str(ROOT / "bin/weles"), str(proj / "proof.c")], cwd=proj, env=wenv,
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(6)
        clip = work / "weles.mp4"
        try:
            with Clip(env, clip):
                time.sleep(0.6)
                subprocess.run(["wtype", "-k", "Shift_L", "-d", "45", code], env=env, capture_output=True)    # WELES indents
                time.sleep(1.0)
                time.sleep(1.2)                         # a beat to read it (Ctrl+S through wtype did not save)
                action(env, "ui:winmenu")
                time.sleep(2.0)
                subprocess.run(["wtype", "-k", "Escape"], env=env, capture_output=True)
                time.sleep(1.0)
        finally:
            editor.terminate()
    gif_from_video(clip, OUT / "weles.gif")


SCENES = {"tour": tour, "presets": presets, "launcher": launcher, "scanner": scanner, "weles": weles}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("scenes", nargs="*", help=", ".join(SCENES))
    a = ap.parse_args()
    wanted = a.scenes or list(SCENES)
    unknown = [s for s in wanted if s not in SCENES]
    if unknown:
        sys.exit(f"no such scene: {', '.join(unknown)} (there are: {', '.join(SCENES)})")
    OUT.mkdir(parents=True, exist_ok=True)
    for scene in wanted:
        work = Path(tempfile.mkdtemp(prefix=f"zoria-show-{scene}-"))
        try:
            SCENES[scene](work)
            gif = OUT / f"{scene}.gif"
            print(f"{scene}: {gif.relative_to(ROOT)} ({gif.stat().st_size / 1e6:.1f} MB)")
        finally:
            shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    main()
