#!/usr/bin/env python3
"""The dock's "this desktop only", in a private session.

    python3 tests/dockperworkspace.py [hyprland|wayfire|labwc]      default: hyprland

The standard window-list protocol does not say which workspace a window is on; Hyprland's IPC and Wayfire's IPC do,
and on labwc the shell learns it from which window labwc activates (services/LabwcWindows.qml), so the dock and the
task strip can list only what runs on the workspace in front. A minimised window must
stay in the dock wherever you are, or it could never be brought back (on Hyprland it lives on the hidden workspace
special:minimized; on Wayfire it keeps the place it had). With the setting off every window is listed everywhere. The
window list panel (TASKS) is not the dock and always spans workspaces. Pins made from the dock follow "pinned
applications per workspace": on, each workspace keeps its own; off, there is one list for all.
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402
import privatewl as wl  # noqa: E402


def call(env, *args):
    return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", "action", *args], env=env, capture_output=True, text=True).stdout.strip()


def titles(env, which):
    return sorted(w["title"] for w in json.loads(call(env, which) or "[]"))


def terminal(title):
    return ["alacritty", "--title", title, "--class", title]


def qtwindow(title):
    """A plain Qt window (software rendered: labwc's headless pixman session has no GL for alacritty)."""
    return [sys.executable, "-c", "from PySide6.QtWidgets import QApplication, QWidget; app = QApplication([]); "
            f"app.setDesktopFileName({title!r}); w = QWidget(); w.setWindowTitle({title!r}); w.resize(400, 300); w.show(); app.exec()"]


class Hyprland:
    from hsession import session
    client = staticmethod(terminal)

    @staticmethod
    def hypr(env, *args):
        return subprocess.run(["hyprctl", *args], env=env, capture_output=True, text=True).stdout.strip()

    @classmethod
    def workspace(cls, env, n):
        wl.dispatch(env, f"hl.dsp.focus({{ workspace = {n} }})", "workspace", str(n))
        time.sleep(1.0)

    @classmethod
    def minimize(cls, env, title):
        addr = next(c["address"] for c in json.loads(cls.hypr(env, "clients", "-j")) if c["title"] == title)
        wl.dispatch(env, f'hl.dsp.window.move({{ workspace = "special:minimized", follow = false, window = "address:{addr}" }})',
                    "movetoworkspacesilent", f"special:minimized,address:{addr}")
        time.sleep(1.0)


class Wayfire:
    from wsession import session
    client = staticmethod(terminal)

    @staticmethod
    def wf(env, *args):
        return subprocess.run([str(ROOT / "bin/revish-helper"), "wf", *args], env=env, capture_output=True, text=True).stdout.strip()

    @classmethod
    def workspace(cls, env, n):
        cls.wf(env, "switch", str(n))
        time.sleep(1.5)

    @classmethod
    def minimize(cls, env, title):
        view = next(v["id"] for v in json.loads(cls.wf(env, "window-rules/list-views")) if v.get("title") == title)
        cls.wf(env, "wm-actions/set-minimized", json.dumps({"view_id": view, "state": True}))
        time.sleep(1.5)


class Labwc:
    from lsession import session
    client = staticmethod(qtwindow)

    @staticmethod
    def workspace(env, n):
        subprocess.run([str(ROOT / "bin/revish-workspaces"), "switch", str(n)], env=env, capture_output=True)
        time.sleep(1.0)

    @staticmethod
    def minimize(env, title):
        call(env, "window", "minimize", title)                  # the windows' app ids are their titles here
        time.sleep(1.0)


def run(comp, this_desktop_only, fails):
    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + ("per workspace: " if this_desktop_only else "everywhere:    ") + what)
        if not ok:
            fails.append(what)

    with comp.session("STANDARD", {"config.dockPerDesktop": this_desktop_only}) as env:
        for number, title in ((1, "one"), (2, "two")):
            comp.workspace(env, number)
            subprocess.Popen(comp.client(title), env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            time.sleep(2.5)
        check(titles(env, "windowList") == ["one", "two"], "the window list (TASKS) always has both")
        for number, expect in ((2, ["two"]), (1, ["one"]), (2, ["two"])):
            comp.workspace(env, number)
            want = expect if this_desktop_only else ["one", "two"]
            check(titles(env, "dockList") == want, f"on workspace {number} the dock lists {want} (got {titles(env, 'dockList')})")
        comp.minimize(env, "one")                         # minimised from workspace 2, while "one" is on workspace 1
        check(titles(env, "dockList") == ["one", "two"], "a minimised window stays in the dock from any workspace")
        comp.workspace(env, 1)
        want = ["one"] if this_desktop_only else ["one", "two"]
        check(titles(env, "dockList") == want, f"on workspace 1 it lists {want} (got {titles(env, 'dockList')})")


def pins(comp, per_workspace, fails):
    """Pinning from the dock: with "pinned per workspace" on, a pin made on workspace 2 stays there; off, it is shared."""
    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + ("own pins:      " if per_workspace else "shared pins:   ") + what)
        if not ok:
            fails.append(what)

    with comp.session("STANDARD", {"config.dockPerDesktop": True, "config.dockPinsPerWorkspace": per_workspace}) as env:
        comp.workspace(env, 1)
        shared = json.loads(call(env, "pins") or "[]")
        comp.workspace(env, 2)
        call(env, "pin", "org.test.Pinned")
        time.sleep(0.5)
        here = json.loads(call(env, "pins") or "[]")
        check(here == shared + ["org.test.Pinned"], f"pinned on workspace 2 (got {here})")
        comp.workspace(env, 1)
        there = json.loads(call(env, "pins") or "[]")
        want = shared if per_workspace else shared + ["org.test.Pinned"]
        check(there == want, f"workspace 1 shows {want} (got {there})")
        comp.workspace(env, 2)
        call(env, "pin", "org.test.Pinned")                          # unpin again
        time.sleep(0.5)
        check(json.loads(call(env, "pins") or "[]") == shared, "unpinning gives back the list it started from")


def main():
    comp = {"hyprland": Hyprland, "wayfire": Wayfire, "labwc": Labwc}[(sys.argv[1:] or ["hyprland"])[0]]
    fails = []
    run(comp, True, fails)
    run(comp, False, fails)
    pins(comp, True, fails)
    pins(comp, False, fails)
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
