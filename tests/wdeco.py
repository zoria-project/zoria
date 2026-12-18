#!/usr/bin/env python3
"""zoria-deco, ZORIA's Wayfire window frames (integrations/wayfire/zoria-deco), in a private headless Wayfire.

    python3 tests/wdeco.py [PRESET ...]

The plugin is built for the installed Wayfire into the test's own folder and loaded instead of the stock `decoration`
from the preset's generated wayfire.ini; Wayfire's `stipc` test plugin moves and clicks the pointer. Two Qt windows per
preset: the frame is drawn (pictures .work/shots/deco-<preset>.png), the client sits inside it, and on STANDARD the
buttons work: maximise fills the output, minimise hides, a drag on the title moves, close closes. No shell runs here.
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests/shim"))
sys.path.insert(0, str(ROOT / "tests"))
import privatewl as wl  # noqa: E402

SHOTS = ROOT / ".work/shots"
PRESETS = ["SLAB WORKSPACE", "HALCYON", "PORCELAIN", "CIRRUS", "AURORA GLASS", "BLACKOUT", "STANDARD"]
BUTTONS = "STANDARD"                # the preset whose buttons are clicked: minimise, maximise and close at the right


def button_centres(conf, width, border):
    """Where each button's middle is, from the frame's left edge: the plugin's own layout (zoria-deco.cpp, layout())."""
    th = int(conf["title_height"])
    size = min(max(int(conf.get("button_size", max(18, th - 4))), 12), max(12, th - 2))
    wide = int(size * 1.25 + 0.5) if conf.get("button_style", "flat") == "flat" else size
    bw, gap, margin = max(size, int(conf.get("button_width", wide))), int(conf.get("button_gap", 4)), int(conf.get("button_margin", 5))
    at, x = {}, border + margin
    for kind in filter(None, conf.get("buttons_left", "").strip().split(",")):
        at[kind] = x + bw // 2
        x += bw + gap
    x = width - border - margin - bw
    for kind in reversed(list(filter(None, conf.get("buttons_right", "").strip().split(",")))):
        at[kind] = x + bw // 2
        x -= bw + gap
    return at


def terminal(title, columns=60, lines=16):
    """alacritty asks for server-side frames (a Qt window here draws its own, so it would test nothing)."""
    return ["alacritty", "--title", title, "--class", title, "-o", f"window.dimensions.columns={columns}",
            "-o", f"window.dimensions.lines={lines}", "-e", "sh", "-c", f"echo client area of {title}; sleep 600"]


class Session:
    def __init__(self, work, preset, plugin):
        import apply
        self.work, self.procs = work, []
        run = work / "run"
        run.mkdir(mode=0o700, parents=True, exist_ok=True)
        cfg = work / "config"
        os.environ.update(ZORIA_BASE_CONFIG_HOME=str(cfg), ZORIA_DECO_SO=str(plugin))
        try:
            apply.apply("wayfire", preset, out=str(work / "wayfire.ini"))
        finally:
            os.environ.pop("ZORIA_BASE_CONFIG_HOME", None)
            os.environ.pop("ZORIA_DECO_SO", None)
        ini = (work / "wayfire.ini").read_text()
        ini = re.sub(r"^(plugins = .*)$", r"\1 stipc", ini, count=1, flags=re.M)
        (work / "wayfire.ini").write_text(ini + "\n[place]\nmode = center\n")
        self.loaded = str(plugin) in ini
        self.env = {k: v for k, v in os.environ.items() if not k.startswith(("REVISH_", "ZAIAC_")) and k not in ("WAYLAND_DISPLAY", "DISPLAY", "WAYFIRE_SOCKET",
                                                                       "HYPRLAND_INSTANCE_SIGNATURE", "XDG_SESSION_ID")}
        self.env.update(XDG_RUNTIME_DIR=str(run), ZORIA_TEST="1", ZORIA_BASE_CONFIG_HOME=str(cfg), XDG_CONFIG_HOME=str(cfg),
                        QT_QPA_PLATFORM="wayland", QT_WAYLAND_DECORATION="", TZ="UTC")
        log = work / "wayfire.log"
        self.procs.append(subprocess.Popen(["wayfire", "-c", str(work / "wayfire.ini")],
                          env={**self.env, "WLR_BACKENDS": "headless", "WLR_LIBINPUT_NO_DEVICES": "1", "WLR_RENDERER": "gles2",
                               "WLR_RENDER_DRM_DEVICE": wl.render_node(), "WLR_HEADLESS_OUTPUTS": "1"},
                          stdout=open(log, "w"), stderr=subprocess.STDOUT))
        name, t0 = "", time.time()
        while time.time() - t0 < 20 and not name:
            m = re.search(r"Using socket name (\S+)", log.read_text(errors="replace"))
            name = m.group(1) if m else ""
            time.sleep(0.3)
        if not name:
            raise RuntimeError("the private Wayfire gave no display:\n" + log.read_text(errors="replace")[-1500:])
        self.env.update(WAYLAND_DISPLAY=name, WAYFIRE_SOCKET=str(run / f"wayfire-{name}-.socket"))
        time.sleep(1.0)
        subprocess.run(["wlr-randr", "--output", "HEADLESS-1", "--custom-mode", "1280x720"], env=self.env, capture_output=True)

    def ipc(self, method, data=None):
        import privatewl
        return privatewl.wayfire_call(self.env, method, data)

    def views(self):
        return [v for v in self.ipc("window-rules/list-views") if v.get("role") == "toplevel" and v.get("mapped")]

    def open(self, title, **size):
        self.procs.append(subprocess.Popen(terminal(title, **size), env=self.env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
        t0 = time.time()
        while time.time() - t0 < 15:
            if any(v["title"] == title for v in self.views()):
                time.sleep(0.8)
                return next(v for v in self.views() if v["title"] == title)
            time.sleep(0.3)
        raise RuntimeError(f"window {title} did not map")

    def until(self, title, cond, timeout=4):
        """The view titled `title` once cond(view) holds (None for a view that is gone), else the last one seen."""
        t0, v = time.time(), None
        while time.time() - t0 < timeout:
            v = next((v for v in self.views() if v["title"] == title), None)
            if cond(v):
                return v
            time.sleep(0.2)
        return v

    def click(self, x, y):
        self.ipc("stipc/move_cursor", {"x": x, "y": y})
        time.sleep(0.15)
        self.ipc("stipc/feed_button", {"combo": "BTN_LEFT", "mode": "full"})
        time.sleep(0.6)

    def shot(self, out):
        subprocess.run(["grim", str(out)], env=self.env)

    def close(self):
        for p in reversed(self.procs):
            p.terminate()
        for p in self.procs:
            try:
                p.wait(5)
            except subprocess.TimeoutExpired:
                p.kill()


def main():
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    import wayfire as W
    import tokens as T
    SHOTS.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix="zoria-wdeco-"))
    try:
        b = subprocess.run(["sh", str(ROOT / "scripts/build-wayfire-deco.sh"), str(work / "plugin")], capture_output=True, text=True)
        plugin = work / "plugin/zoria-deco.so"
        check(b.returncode == 0 and plugin.is_file(), "the plugin builds for the installed Wayfire" + ("" if b.returncode == 0 else "\n" + b.stderr[-1500:]))
        if not plugin.is_file():
            raise SystemExit(1)
        for preset in sys.argv[1:] or PRESETS:
            s = Session(work / preset.replace(" ", "-").replace("/", "-"), preset, plugin)
            try:
                check(s.loaded, f"{preset}: wayfire.ini loads zoria-deco instead of decoration")
                log = (s.work / "wayfire.log").read_text(errors="replace")
                check("zoria-deco: frames from" in log, f"{preset}: the plugin is loaded and reads its look")
                one = s.open("one", columns=70, lines=18)
                two = s.open("two", columns=50, lines=10)
                t = T.tokens(preset)
                conf = dict(line.split(" = ", 1) for line in W.deco_conf(t).splitlines()[1:])
                border = int(conf.get("outline_width", 0)) + int(conf.get("band_width", 1)) + int(conf.get("inner_width", 0))
                top = border + int(conf["title_height"])
                g, c = two["geometry"], two["base-geometry"]
                check((c["x"] - g["x"], c["y"] - g["y"], g["width"] - c["width"], g["height"] - c["height"]) == (border, top, 2 * border, top + border),
                      f"{preset}: the frame wraps the client (frame {g}, client {c}; border {border}, top {top})")
                out = SHOTS / f"deco-{preset.lower().replace(' ', '-').replace('/', '-')}.png"
                s.shot(out)
                check(out.is_file() and out.stat().st_size > 3000, f"{preset}: picture {out.name}")
                if preset == BUTTONS:
                    th = int(conf["title_height"])
                    g = two["geometry"]
                    at, mid = lambda g, kind: g["x"] + button_centres(conf, g["width"], border)[kind], lambda g: g["y"] + border + th // 2
                    s.click(at(g, "maximize"), mid(g))
                    v = s.until("two", lambda v: v and v["geometry"]["width"] >= 1270)
                    check(v["geometry"]["width"] >= 1270, f"maximise fills the output ({v['geometry']})")
                    s.click(at(v["geometry"], "maximize"), mid(v["geometry"]))
                    v = s.until("two", lambda v: v and v["geometry"]["width"] == g["width"])
                    check(v["geometry"]["width"] == g["width"], f"and a second click restores it ({v['geometry']})")
                    g = v["geometry"]
                    s.ipc("stipc/move_cursor", {"x": g["x"] + g["width"] // 2, "y": mid(g)})
                    s.ipc("stipc/feed_button", {"combo": "BTN_LEFT", "mode": "press"})
                    time.sleep(0.3)
                    for step in range(1, 6):
                        s.ipc("stipc/move_cursor", {"x": g["x"] + g["width"] // 2 + 16 * step, "y": mid(g) + 10 * step})
                        time.sleep(0.05)
                    s.ipc("stipc/feed_button", {"combo": "BTN_LEFT", "mode": "release"})
                    v = s.until("two", lambda v: v and (v["geometry"]["x"], v["geometry"]["y"]) != (g["x"], g["y"]))
                    moved = (v["geometry"]["x"] - g["x"], v["geometry"]["y"] - g["y"])
                    check(moved == (80, 50), f"a drag on the title moves the window {moved}")
                    g = v["geometry"]
                    s.click(at(g, "minimize"), mid(g))                                       # minimise, left of maximise
                    v = s.until("two", lambda v: v is None or v.get("minimized") is True)
                    check(v is None or v.get("minimized") is True, "minimise hides it")
                    g = next(v for v in s.views() if v["title"] == "one")["geometry"]
                    s.click(at(g, "close"), mid(g))
                    v = s.until("one", lambda v: v is None)
                    check(v is None, "close closes the other window")
                    time.sleep(0.5)
                    check(s.procs[0].poll() is None, "Wayfire keeps running after a framed window is gone")
            finally:
                s.close()
                shutil.copy(s.work / "wayfire.log", SHOTS / "wdeco-wayfire.log")
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
