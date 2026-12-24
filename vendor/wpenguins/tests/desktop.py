#!/usr/bin/env python3
"""WPenguins in a Wayfire of its own (headless; nothing here joins the desktop you are at): they come down, stand on the
windows, are thrown off a window that is carried, let clicks through, hide from a full screen, rest on battery.

    python3 tests/desktop.py [--shots DIR]        needs wayfire (with its stipc plugin), alacritty, grim, dbus-daemon
"""
import glob
import json
import os
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parents[1]
WP = str(HERE / "bin/wpenguins")
SHOTS = Path(sys.argv[sys.argv.index("--shots") + 1]) if "--shots" in sys.argv else None
INI = """[core]
plugins = ipc ipc-rules stipc decoration move place vswitch wm-actions command
xwayland = false
vwidth = 2
vheight = 1
[command]
[decoration]
title_height = 28
[place]
mode = cascade
[output:HEADLESS-1]
mode = 1920x1080
"""


class Wayfire:
    def __init__(self, path):
        self.s = socket.socket(socket.AF_UNIX)
        self.s.connect(path)

    def __call__(self, method, **data):
        b = json.dumps({"method": method, "data": data}).encode()
        self.s.sendall(struct.pack("<I", len(b)) + b)
        return json.loads(self.take(struct.unpack("<I", self.take(4))[0]))

    def take(self, n):
        out = b""
        while len(out) < n:
            out += self.s.recv(n - len(out)) or sys.exit("Wayfire is gone")
        return out


def main():
    fails, procs = [], []
    work = Path(tempfile.mkdtemp(prefix="wpenguins-"))
    run = work / "run"
    run.mkdir(mode=0o700)

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what, flush=True)
        if not ok:
            fails.append(what)

    def until(test, secs, step=0.1):
        end = time.time() + secs
        while time.time() < end:
            if test():
                return True
            time.sleep(step)
        return False

    try:
        (work / "wayfire.ini").write_text(INI)
        env = {k: v for k, v in os.environ.items() if k not in ("WAYLAND_DISPLAY", "DISPLAY", "WAYFIRE_SOCKET", "DBUS_SESSION_BUS_ADDRESS", "HYPRLAND_INSTANCE_SIGNATURE")}
        env.update(XDG_RUNTIME_DIR=str(run), XDG_CONFIG_HOME=str(work / "config"), XDG_CURRENT_DESKTOP="Wayfire", WPENGUINS_POWER=str(work / "power"))
        bus = subprocess.Popen(["dbus-daemon", "--session", "--nofork", "--print-address", f"--address=unix:path={run}/bus"], env=env, stdout=subprocess.PIPE, text=True, stderr=subprocess.DEVNULL)
        procs.append(bus)
        env["DBUS_SESSION_BUS_ADDRESS"] = bus.stdout.readline().strip()
        log = work / "wayfire.log"
        nodes = sorted(glob.glob("/dev/dri/renderD*"))
        node = os.environ.get("WLR_RENDER_DRM_DEVICE") or next((n for n in nodes if "nvidia" not in os.path.realpath(f"/sys/class/drm/{Path(n).name}/device/driver")), nodes[0] if nodes else "")
        procs.append(subprocess.Popen(["wayfire", "-c", str(work / "wayfire.ini")], stdout=log.open("w"), stderr=subprocess.STDOUT,
                                      env={**env, "WLR_BACKENDS": "headless", "WLR_LIBINPUT_NO_DEVICES": "1", "WLR_RENDERER": "gles2", "WLR_RENDER_DRM_DEVICE": node}))
        name = []
        if not until(lambda: name.extend(re.findall(r"Using socket name (\S+)", log.read_text(errors="replace"))) or name, 15):
            print(log.read_text()[-1500:])
            sys.exit("the private Wayfire did not start")
        env.update(WAYLAND_DISPLAY=name[0], WAYFIRE_SOCKET=str(run / f"wayfire-{name[0]}-.socket"))
        until(lambda: Path(env["WAYFIRE_SOCKET"]).exists(), 5)
        time.sleep(1)
        wf = Wayfire(env["WAYFIRE_SOCKET"])

        def call(member, *a):
            r = subprocess.run(["dbus-send", "--session", "--print-reply=literal", "--dest=io.github.zoria_project.wpenguins", "/", "io.github.zoria_project.wpenguins." + member, *a], env=env, capture_output=True, text=True)
            return r.stdout.strip()

        def where():
            return json.loads(call("Where") or "{}").get("HEADLESS-1", {"birds": [], "seen": None, "moving": None, "windows": -1})

        def on(view):
            return [b for b in where()["birds"] if b["on"] == view]

        def shot(n):
            if SHOTS:
                subprocess.run(["grim", str(SHOTS / f"wp-{n}.png")], env=env)

        def views():
            return {v["title"]: v for v in wf("window-rules/list-views") if v["app-id"] == "Alacritty"}

        shell = "printf '\\033]11;#0a0b0c\\007'; exec sleep 300"
        for t in ("left", "right", "low"):
            procs.append(subprocess.Popen(["alacritty", "-T", t, "-e", "sh", "-c", shell], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
        until(lambda: len(views()) == 3, 15)
        places = {"left": (150, 470, 720, 440), "right": (1010, 330, 640, 390), "low": (700, 730, 480, 230)}

        def placed():                                                  # Wayfire puts a new window somewhere itself, a moment later
            now, right = views(), True
            for t, (x, y, w, h) in places.items():
                if (now[t]["geometry"]["x"], now[t]["geometry"]["y"]) != (x, y):
                    wf("window-rules/configure-view", id=now[t]["id"], geometry={"x": x, "y": y, "width": w, "height": h})
                    right = False
            return right
        until(placed, 8, 0.4)
        time.sleep(0.8)
        check(placed(), "three windows stand where the test wants them")

        out = open(work / "wp.log", "w")
        wp = subprocess.Popen([WP, "-n", "16", "--colours", "ghost"], env=env, stdout=out, stderr=subprocess.STDOUT)
        procs.append(wp)
        check(until(lambda: len(where()["birds"]) == 16, 8), "sixteen are out")
        if fails:
            print("     it said:", (work / "wp.log").read_text()[-800:], subprocess.run(["dbus-send", "--session", "--print-reply", "--dest=io.github.zoria_project.wpenguins", "/", "io.github.zoria_project.wpenguins.Where"], env=env, capture_output=True, text=True))
            return 1
        until(lambda: where()["windows"] == 3, 3)
        s = where()
        check(s["windows"] == 3 and s["seen"] is True, f"they know of three windows {s['windows']} {s['seen']}")
        sheet = [v for v in wf("window-rules/list-views") if v["app-id"] == "wpenguins"]
        check(len(sheet) == 1 and sheet[0]["layer"] == "top" and sheet[0]["geometry"]["width"] == 1920 and sheet[0]["geometry"]["height"] == 1080, f"one sheet over the whole screen {[(v['layer'], v['geometry']) for v in sheet]}")
        check(until(lambda: sum(b["on"] != 0 for b in where()["birds"]) >= 4, 15), "after a while some stand on windows")
        tops = {v["id"]: v["geometry"] for v in views().values()}
        bad = [b for b in where()["birds"] if b["on"] and b["does"] != "climb" and abs(tops[b["on"]]["y"] - b["y"]) > 1]
        check(not bad, f"right on their upper edges {bad[:2]}")
        shot("1-out")

        # clicks and the pointer go through
        for t in ("left", "right"):
            g = views()[t]["geometry"]
            wf("stipc/move_cursor", x=g["x"] + 40, y=g["y"] + 120)
            wf("stipc/feed_button", combo="BTN_LEFT", mode="full")
            time.sleep(0.4)
            check(views()[t]["activated"], f"a click under the sheet reaches the window ({t})")

        # what it costs
        def cpu(pid):
            f = Path(f"/proc/{pid}/stat").read_text().rsplit(")", 1)[1].split()
            return (int(f[11]) + int(f[12])) / os.sysconf("SC_CLK_TCK")
        c0, t0 = cpu(wp.pid), time.time()
        time.sleep(6)
        cost = 100 * (cpu(wp.pid) - c0) / (time.time() - t0)
        rss = int(re.search(r"VmRSS:\s+(\d+)", Path(f"/proc/{wp.pid}/status").read_text()).group(1)) // 1024
        check(cost < 6, f"sixteen of them take {cost:.1f}% of one core and {rss} MB")

        # the busiest window is carried by its title bar
        busy = max(tops, key=lambda i: len(on(i)))
        until(lambda: len(on(busy)) >= 2, 12)
        had = len(on(busy))
        g = next(v["geometry"] for v in views().values() if v["id"] == busy)
        wf("window-rules/focus-view", id=busy)
        wf("stipc/move_cursor", x=g["x"] + 120, y=g["y"] + 12)
        time.sleep(0.2)
        wf("stipc/feed_button", combo="BTN_LEFT", mode="press")
        for i in range(1, 9):
            wf("stipc/move_cursor", x=g["x"] + 120 + i * 12, y=g["y"] + 12 - i * 6)
            time.sleep(0.04)
        time.sleep(0.15)
        until(lambda: len(on(busy)) < had, 1.5)
        thrown = had - len(on(busy))
        shot("2-carried")
        wf("stipc/feed_button", combo="BTN_LEFT", mode="release")
        moved = next(v["geometry"] for v in views().values() if v["id"] == busy)
        check(had >= 1 and moved["x"] != g["x"] and thrown >= 1, f"a window carried away throws off who stood on it ({had} stood, {thrown} thrown; {g} -> {moved})")

        # a full screen
        big = views()["low"]["id"]
        wf("wm-actions/set-fullscreen", view_id=big, state=True)
        check(until(lambda: where()["seen"] is False and where()["moving"] is False, 4), "behind a full screen they are not drawn, and nothing runs")
        wf("wm-actions/set-fullscreen", view_id=big, state=False)
        check(until(lambda: where()["seen"] and where()["moving"], 4), "and after it they are there again")

        # a closed window
        until(lambda: len(on(big)) > 0, 12)
        wf("window-rules/close-view", id=big)
        check(until(lambda: where()["windows"] == 2 and not on(big), 4), "nobody stands on a window that was closed")

        # another workspace: its windows are not here
        wf("vswitch/set-workspace", x=1, y=0, **{"output-id": wf("window-rules/list-outputs")[0]["id"]})
        check(until(lambda: where()["windows"] == 0, 4), f"on an empty workspace there is only the ground {where()['windows']}")
        wf("vswitch/set-workspace", x=0, y=0, **{"output-id": wf("window-rules/list-outputs")[0]["id"]})
        check(until(lambda: where()["windows"] == 2, 4), "and back they find the windows")

        # told anew by a second call; on battery they rest
        r = subprocess.run([WP, "-n", "5", "--colours", "plain"], env=env, capture_output=True, text=True, timeout=10)
        check(r.returncode == 0 and len(where()["birds"]) == 5, f"a second call tells the first one: five now {r.stderr}")
        r = subprocess.run([WP, "--colours", "mud"], env=env, capture_output=True, text=True, timeout=10)
        check(r.returncode == 2 and "mud" in r.stderr, "what it does not know it says")
        cell = work / "power/BAT0"
        cell.mkdir(parents=True)
        (cell / "type").write_text("Battery\n")
        (cell / "status").write_text("Discharging\n")
        subprocess.run([WP, "--battery", "rest"], env=env, timeout=10)
        check(until(lambda: all(b["does"] == "sit" for b in where()["birds"]) and not where()["moving"], 25), f"on battery they come down, sit, and nothing runs {[b['does'] for b in where()['birds']]}")
        c0 = cpu(wp.pid)
        time.sleep(2)
        check(cpu(wp.pid) - c0 <= 0.02, "resting costs nothing")
        shot("3-rest")
        ppm = subprocess.run(["grim", "-t", "ppm", "-"], env=env, capture_output=True).stdout
        px = ppm[-1920 * 1080 * 3:]
        busyplaces = [(b["x"] - 40, b["y"] - 60, b["x"] + 40, b["y"] + 4) for b in where()["birds"]]
        busyplaces += [(g["x"] - 1, g["y"] - 1, g["x"] + g["width"] + 1, g["y"] + g["height"] + 1) for g in (v["geometry"] for v in views().values())]
        ground, crumbs = px[1910 * 3:1910 * 3 + 3], 0
        for y in range(1080):
            row = px[y * 5760:(y + 1) * 5760]
            if row == ground * 1920:
                continue
            crumbs += sum(row[x * 3:x * 3 + 3] != ground and not any(a <= x <= c and b <= y <= d for a, b, c, d in busyplaces) for x in range(1920))
        check(crumbs == 0, f"and they left no crumbs behind them ({crumbs} dots)")
        subprocess.run([WP, "--battery", "play"], env=env, timeout=10)
        check(until(lambda: where()["moving"] and any(b["does"] != "sit" for b in where()["birds"]), 8), "told to play all the same, they get up")
        subprocess.run([WP, "--toggle"], env=env, timeout=10)
        try:
            code = wp.wait(5)
        except subprocess.TimeoutExpired:
            code = "still there"
        check(code == 0, f"--toggle calls them in ({code})")

        # kept by a desktop: through a pipe, and with a taking over
        def keep(*a):
            p = subprocess.Popen([WP, "--keeper", *a], env=env, stdin=subprocess.PIPE, stdout=out, stderr=subprocess.STDOUT, text=True)
            procs.append(p)
            return p

        def tell(p, **what):
            p.stdin.write(json.dumps(what) + "\n")
            p.stdin.flush()

        def ends(p):
            try:
                return p.wait(6)
            except subprocess.TimeoutExpired:
                return "still there"
        one = keep("-n", "3", "--battery", "play")
        check(until(lambda: len(where()["birds"]) == 3, 8), "a desktop keeps them: three are out")
        two = keep("-n", "4", "--battery", "play")
        check(ends(one) == 4 and until(lambda: len(where()["birds"]) == 4, 8), "another keeper takes them over, and the first one is told so (4)")
        tell(two, args=["-n", "6", "--colours", "R=#00ff00"])
        check(until(lambda: len(where()["birds"]) == 6, 4), "it is told through the pipe: six")
        tell(two, hidden=True)
        check(until(lambda: where()["seen"] is False and where()["moving"] is False, 4), "hidden: not drawn, and nothing runs")
        tell(two, hidden=False)
        check(until(lambda: where()["seen"] and where()["moving"], 4), "and back")
        tell(two, still=True)
        check(until(lambda: not where()["moving"] and all(b["does"] == "sit" for b in where()["birds"]), 1.5), "less motion: they sit at once, with no way down to be seen")
        tell(two, still=False)
        check(until(lambda: where()["moving"], 4), "and move again")
        subprocess.run([WP, "--stop"], env=env, timeout=10)
        check(ends(two) == 0, "called in by hand: it ends with 0")
        three = keep("-n", "2")
        until(lambda: len(where()["birds"]) == 2, 8)
        three.stdin.close()
        check(ends(three) == 0, "and with the pipe it ends too")
        out.close()
        said = (work / "wp.log").read_text()
        check(not said.strip(), f"and it had nothing to complain of {said[:400]!r}")
    finally:
        for p in reversed(procs):
            p.terminate()
        for p in reversed(procs):
            try:
                p.wait(6)
            except subprocess.TimeoutExpired:
                p.kill()
        shutil.rmtree(work, ignore_errors=True)
    print("PASS" if not fails else f"{len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
