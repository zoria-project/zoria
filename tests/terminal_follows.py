"""The terminal follows the desktop's colours (2026-12-05: "alacritty's theming does not change with the desktop's").
A real alacritty in a private labwc session, started as the shell's keys start it (scripts/with-profile.sh): after each
preset switch its background on the screen is the preset's. The six head presets used to keep palettes of their own,
five of them nearly the same black, so a switch between them looked like nothing happened.

    python3 tests/terminal_follows.py
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402

SHOTS = ROOT / ".work/shots"
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def main():
    from PIL import Image
    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("STANDARD") as env:
        work = Path(env["REVISH_WORK"])
        prof = Path(subprocess.run([str(ROOT / "bin/revish-helper"), "profile", "path"], env=env, capture_output=True, text=True).stdout.strip())

        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def written():
            f = prof / "alacritty/revish.toml"
            return next((ln.split('"')[1] for ln in f.read_text().splitlines() if ln.startswith("background")), "") if f.exists() else ""

        def on_screen(name):
            p = SHOTS / f"terminal-{name}.png"
            subprocess.run(["grim", str(p)], env=env, check=True)
            return "#%02x%02x%02x" % Image.open(p).convert("RGB").getpixel((640, 380))

        def desktop():
            return json.loads(ipc("action", "get", "theme.bg") or '""').lower()

        def settle(name):
            end = time.time() + 20
            while time.time() < end and not (written() == desktop() and on_screen(name) == desktop()):
                time.sleep(0.5)
            return written(), on_screen(name), desktop()

        time.sleep(3)
        term = subprocess.Popen(["sh", str(ROOT / "scripts/with-profile.sh"), "alacritty"], env=env, stdout=open(work / "alacritty.log", "w"), stderr=subprocess.STDOUT)
        time.sleep(3)
        seen = set()
        for name in ("STANDARD", "PORCELAIN", "GHOST", "SLAB WORKSPACE", "CARBON"):
            if name != "STANDARD":
                ipc("action", "preset", name)
                time.sleep(4)
            w, s, d = settle(name.lower().replace(" ", "-"))
            check(w == d and s == d and term.poll() is None, f"{name}: the terminal's background is the desktop's ({d}: written {w}, on screen {s})")
            seen.add(s)
        check(len(seen) == 5, f"five looks, five different terminals ({sorted(seen)})")
        term.terminate()
    print("terminal: all good" if not fails else f"terminal: {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
