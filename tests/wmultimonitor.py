#!/usr/bin/env python3
"""More than one screen on Wayfire, in a private headless session: two outputs, the second at scale 1.5.

    python3 tests/wmultimonitor.py

Wayfire cannot add an output while it runs (no IPC for that), so the session starts with two. The shell must put its
wallpaper and its dock on both, each as wide as its own output's logical size, and still switch workspaces.
The Hyprland counterpart, with plugging and unplugging, is tests/multimonitor.py.
"""
import json
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from runtime_warnings import KNOWN  # noqa: E402
from shots import ROOT  # noqa: E402
from wsession import ipc, session  # noqa: E402

SECOND = "[output:HEADLESS-2]\nmode = 1280x720@60000\nposition = 1280,0\nscale = 1.5\n"


def wf(env, *args):
    return subprocess.run([str(ROOT / "bin/revish-helper"), "wf", *args], env=env, capture_output=True, text=True).stdout.strip()


def bar_inset(preset="STANDARD"):
    """Both sides' gap round the bar: a tonal panel floats barMargin from the edges (Config.barInset), else none."""
    from shots import bundle
    v = bundle(preset)
    inset = int(v.get("config.barMargin", 0)) if v.get("config.tonal") or v.get("config.desktopLayout") not in ("panel", "bottom-panel") else 0
    if v.get("config.barIslands"):                     # as pieces the bar floats at least 8 px off every edge (Bar.qml)
        inset = max(inset, 8)
    return 2 * inset


def main():
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    with session("STANDARD", outputs=2, ini_extra=SECOND) as env:
        outputs = {o["id"]: o for o in json.loads(wf(env, "window-rules/list-outputs"))}
        check(len(outputs) == 2, f"two outputs ({', '.join(o['name'] for o in outputs.values())})")
        widths = sorted(round(o["geometry"]["width"]) for o in outputs.values())
        check(widths == [853, 1280], f"one at scale 1 and one at 1.5 (logical widths {widths})")
        surfaces = {}
        for v in json.loads(wf(env, "window-rules/list-views")):
            if v.get("role") == "desktop-environment" and v.get("app-id") in ("revish-wallpaper", "dock"):
                surfaces.setdefault(v["output-id"], {})[v["app-id"]] = v
        for oid, o in outputs.items():
            here = surfaces.get(oid, {})
            check(set(here) == {"revish-wallpaper", "dock"}, f"{o['name']}: the wallpaper and the dock are there ({sorted(here)})")
            dock = here.get("dock")
            want = round(o["geometry"]["width"]) - bar_inset()
            check(bool(dock) and abs(round(dock["geometry"]["width"]) - want) <= 1,
                  f"{o['name']}: the bar spans the output's logical width, less its gaps ({dock and dock['geometry']['width']} of {want})")
        wf(env, "switch", "3")
        check(wf(env, "state").splitlines()[:1] == ["CUR 3"], "workspaces still switch with two outputs")
        check(ipc(env, "inspect").startswith("{"), "the shell answers")

    log = re.sub(r"\x1b\[[0-9;]*m", "", (ROOT / ".work/shots/wsession.log").read_text(errors="replace"))
    bad = [l for l in log.splitlines() if re.search(r"\b(WARN|ERROR)\b", l) and not KNOWN.search(l)]
    check(not bad, "no warning with two outputs" + "".join("\n       " + l[:200] for l in bad[:6]))
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
