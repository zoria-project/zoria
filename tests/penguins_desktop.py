"""WPenguins in a whole private session: off until asked for; the switch lets them out in the preset's colours and calls them
in; they know the windows and leave the mouse to them; behind the lock and with reduced motion nothing runs; ended by force
they come again, called in by hand the switch goes off.

    python3 tests/penguins_desktop.py [PRESET]
"""
import json
import os
import signal
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from wsession import ROOT, session  # noqa: E402

SHOTS = ROOT / ".work/shots"
PROGRAM = ROOT / "bin/zoria-wpenguins"
failures = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures.append(what)


def wait(f, seconds=10):
    end = time.time() + seconds
    while time.time() < end:
        if f():
            return True
        time.sleep(0.15)
    return False


def main():
    preset = sys.argv[1] if len(sys.argv) > 1 else "GHOST"
    subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "wpenguins"], check=True)
    SHOTS.mkdir(parents=True, exist_ok=True)
    with session(preset, plugins_extra=("stipc",), ini_extra="[output:HEADLESS-1]\nmode = 1920x1080\n", env_extra={"WPENGUINS_POWER": "/nowhere"}) as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

        def wf(method, data=None):
            r = subprocess.run([str(ROOT / "bin/zoria-helper"), "wf", method] + ([json.dumps(data)] if data is not None else []), env=env, capture_output=True, text=True)
            return json.loads(r.stdout or "null")

        def status():
            return json.loads(ipc("penguins", "status") or "{}")

        def where():
            r = subprocess.run(["dbus-send", "--session", "--print-reply=literal", "--dest=io.github.zoria_project.wpenguins", "/", "io.github.zoria_project.wpenguins.Where"], env=env, capture_output=True, text=True)
            return json.loads(r.stdout.strip() or "{}").get("HEADLESS-1", {"birds": [], "windows": -1, "seen": None, "moving": None, "ground": 0})

        def running():
            mine = []
            for q in Path("/proc").glob("[0-9]*"):
                try:
                    if b"zoria-wpenguins" in (q / "cmdline").read_bytes().split(b"\0")[0] and env["XDG_RUNTIME_DIR"].encode() in (q / "environ").read_bytes():
                        mine.append(int(q.name))
                except OSError:
                    pass
            return mine

        ipc("action", "setting", "config.reducedMotion", "false")
        s = status()
        check(wait(lambda: status().get("built")) and s["on"] is False and not running(), f"off until asked for ({s})")
        window = subprocess.Popen(["alacritty", "-T", "shelf", "-e", "sleep", "300"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        mine = lambda: next((v for v in wf("window-rules/list-views") or [] if v.get("title") == "shelf"), None)  # noqa: E731
        wait(mine)
        wf("window-rules/configure-view", {"id": mine()["id"], "geometry": {"x": 360, "y": 420, "width": 1200, "height": 420}})
        ipc("penguins", "count", "14")
        ipc("penguins", "toggle")
        check(wait(lambda: len(where()["birds"]) == 14), f"the switch lets them out, fourteen ({status()})")
        want = preset.lower() if preset in ("GHOST", "REDLINE", "SACCHARIN", "CIRRUS") else "R=#"
        check(want in status()["how"]["args"][3], f"in the preset's colours ({status()['how']['args'][3]})")
        check(wait(lambda: where()["windows"] == 1), "they know the window")
        area = wf("window-rules/list-outputs")[0]["workarea"]
        check(where()["ground"] == area["y"] + area["height"], f"their ground is where the windows' room ends ({where()['ground']})")
        check(wait(lambda: sum(b["on"] != 0 for b in where()["birds"]) >= 3, 20), "and stand on it")
        subprocess.run(["grim", str(SHOTS / f"penguins-{preset.lower()}.png")], env=env, timeout=20)

        # the desktop's own menu opens under their sheet
        def layers():
            return sum(v.get("mapped", False) for v in wf("window-rules/list-views") or [] if v.get("role") == "desktop-environment")
        before = layers()
        wf("stipc/move_cursor", {"x": 1700, "y": 700})
        wf("stipc/feed_button", {"mode": "full", "combo": "BTN_RIGHT"})
        check(wait(lambda: layers() > before, 5), f"a right click on the bare desktop is still the desktop's ({before}, {layers()})")
        for state in (True, False):
            wf("stipc/feed_key", {"key": "KEY_ESC", "state": state})

        ipc("action", "setting", "config.reducedMotion", "true")
        check(wait(lambda: where()["moving"] is False and all(b["does"] == "sit" for b in where()["birds"]), 4), "less motion: they sit, and nothing runs")
        ipc("action", "setting", "config.reducedMotion", "false")
        check(wait(lambda: where()["moving"], 4), "and move again")

        pids = running()
        os.kill(pids[0], signal.SIGKILL)
        check(wait(lambda: running() and running() != pids and len(where()["birds"]) == 14), "ended by force, they come again")
        subprocess.run([str(PROGRAM), "--stop"], env=env, timeout=10)
        check(wait(lambda: status()["on"] is False and not running(), 6), f"called in by hand, the switch goes off ({status()})")
        ipc("penguins", "toggle")
        check(wait(lambda: len(where()["birds"]) == 14), "and on again")
        ipc("penguins", "toggle")
        check(wait(lambda: not running(), 6), "switched off: nothing is left running")
        window.terminate()
    print(f"{len(failures)} failed" if failures else "all good")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
