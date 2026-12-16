"""Touchpad gestures (ROADMAP 30): what the Wayfire and Hyprland adapters write is taken by the real compositors
without a complaint, in private sessions. A gesture itself cannot be made here (there is no touchpad to move): this
checks the configuration, not a swipe.

    python3 tests/gestures_config.py [wayfire|hyprland|hyprland-lua]...
"""
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402

fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def helper(env, *a):
    return subprocess.run([str(ROOT / "bin/revish-helper"), *a], env=env, capture_output=True, text=True, timeout=60)


def wayfire():
    from wsession import session
    with session("standard") as env:
        work = Path(env["REVISH_WORK"])
        ini = next(p for p in [work.parent / "wayfire.ini", work / "wayfire.ini"] + list(Path(env["XDG_CONFIG_HOME"]).rglob("wayfire.ini")) if p.exists())
        text = ini.read_text()
        check("vswipe" in text.split("plugins =")[-1].split("\n")[0] and "[vswipe]\nenable_horizontal = true\nenable_vertical = false\nfingers = 3" in text,
              "Wayfire: a three-finger swipe sideways moves the desktops (vswipe)")
        check("| swipe up 3" in text and "| pinch in 3" in text and "binding_gesture_down = swipe down 3" in text and "binding_gesture_pinchout = pinch out 3" in text,
              "Wayfire: up is the overview, a pinch the grid, down the desktop")
        time.sleep(2)
        logs = "".join(p.read_text(errors="replace") for p in list(work.glob("wayfire*.log")) + list(work.parent.glob("wayfire*.log")))
        bad = [ln for ln in logs.splitlines() if ("swipe" in ln or "pinch" in ln or "vswipe" in ln or "gesture" in ln) and ("EE" in ln or "rror" in ln or "nvalid" in ln or "ould not" in ln)]
        check(not bad, f"Wayfire takes them without a complaint ({bad[:2]})")
        helper(env, "input", "set", "gestureFingers", "4")
        helper(env, "input", "set", "gestures", "off")
        made = Path(env["XDG_CONFIG_HOME"]) / "revish/wayfire.ini"          # what the settings write (the session's own file includes it)
        text = made.read_text() if made.exists() else ini.read_text()
        check("vswipe" not in text and "swipe" not in text and "pinch" not in text, "switched off: nothing of it is left in Wayfire's file")


def hyprland(lua):
    from hsession import session
    with session("standard", lua=lua) as env:
        def errors():
            return subprocess.run(["hyprctl", "configerrors"], env=env, capture_output=True, text=True).stdout.strip()
        name = "Hyprland (Lua)" if lua else "Hyprland"
        conf = "".join(p.read_text() for p in Path(env["XDG_CONFIG_HOME"]).rglob("revish*") if p.suffix in (".conf", ".lua"))
        check(("hl.gesture({ fingers = 3" if lua else "gesture = 3, horizontal, workspace") in conf and "ui:overview" in conf, f"{name}: the gestures are written")
        check(errors() == "", f"{name} takes them without a complaint ({errors()[:200]!r})")
        helper(env, "input", "set", "gestureFingers", "4")
        time.sleep(1.5)
        conf = "".join(p.read_text() for p in Path(env["XDG_CONFIG_HOME"]).rglob("revish*") if p.suffix in (".conf", ".lua"))
        check(("fingers = 4" if lua else "gesture = 4, horizontal") in conf and errors() == "", f"{name}: four fingers, still no complaint ({errors()[:200]!r})")
        helper(env, "input", "set", "gestures", "off")
        time.sleep(1.0)
        conf = "".join(p.read_text() for p in Path(env["XDG_CONFIG_HOME"]).rglob("revish*") if p.suffix in (".conf", ".lua"))
        check("gesture" not in conf.replace("gestures", ""), f"{name}: switched off, nothing of it is left")


def main():
    which = sys.argv[1:] or ["wayfire", "hyprland", "hyprland-lua"]
    for w in which:
        if w == "wayfire":
            wayfire()
        else:
            hyprland(w.endswith("lua"))
    print("gestures: all good" if not fails else f"gestures: {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
