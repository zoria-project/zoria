#!/usr/bin/env python3
"""The admin panel by keyboard and mouse, in a private Wayfire session (its stipc plugin gives the test keys and a pointer):
the keys written along the bottom work as soon as it opens; the selection stays with a process, not with its line, when the
list sorts itself anew, and "CONFIRM?" is answered only about the row it was asked of; the shells are as narrow as they are
dragged. The process list is a stand-in ps, and what is ended are this test's own sleeping children.

    python3 tests/admin_panel.py [folder for pictures]
"""
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from wsession import ROOT, session  # noqa: E402

fails = []
PICTURES = Path(sys.argv[1]) if len(sys.argv) > 1 else None


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def main():
    tmp = Path(tempfile.mkdtemp(prefix="za", dir="/tmp"))
    (tmp / "bin").mkdir()
    listing = tmp / "list"
    (tmp / "bin/ps").write_text(f'#!/bin/sh\ncase "$*" in "-eo pid=,user=,pcpu=,"*) exec cat {listing};; esac\nexec /usr/bin/ps "$@"\n')
    (tmp / "bin/ps").chmod(0o755)
    kids = [subprocess.Popen(["sleep", "300"]) for _ in range(5)]
    me = subprocess.run(["id", "-un"], capture_output=True, text=True).stdout.strip()

    def order(*which):
        text = "".join(f"{kids[i].pid} {me} {50 - n}.0 0.1 1024 sleeper-{i}\n" for n, i in enumerate(which))
        (tmp / "new").write_text(text)
        (tmp / "new").rename(listing)
    order(0, 1, 2, 3, 4)
    path = f"{tmp / 'bin'}:{wl.TEST_BIN}:/usr/local/bin:/usr/bin"
    try:
        with session("STANDARD", plugins_extra=("stipc",), ini_extra="[output:HEADLESS-1]\nmode = 1920x1080\n",
                     env_extra={"ZORIA_ADMIN_PANEL": "1", "PATH": path, "SHELL": "/bin/sh", "USER": me}) as env:
            def call(*a):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

            def st():
                try:
                    return json.loads(call("admin", "state") or "{}")
                except ValueError:
                    return {}

            def wait(cond, seconds=12):
                t0 = time.time()
                while time.time() - t0 < seconds and not cond(st()):
                    time.sleep(0.2)
                return st()

            def key(name, *held):
                for k in held:
                    wl.wayfire_call(env, "stipc/feed_key", {"key": k, "state": True})
                for down in (True, False):
                    wl.wayfire_call(env, "stipc/feed_key", {"key": name, "state": down})
                    time.sleep(0.05)
                for k in held:
                    wl.wayfire_call(env, "stipc/feed_key", {"key": k, "state": False})
                time.sleep(0.35)

            def shot(name):
                if PICTURES:
                    subprocess.run(["grim", str(PICTURES / f"{name}.png")], env=env)

            def layout():
                found = list((Path(env["ZORIA_WORK"]) / "state").glob("quickshell/by-shell/*/admin-layout.json"))
                return json.loads(found[0].read_text()) if found else {}

            state = next((Path(env["ZORIA_WORK"]) / "state").glob("quickshell/by-shell/*/settings.json")).parent
            (state / "admin-layout.json").write_text(json.dumps({"cardW": 1600, "cardH": 940, "catW": 190, "rightFrac": 0.21}))

            call("action", "run", "ui:admin")
            time.sleep(3)
            key("KEY_3")
            s = wait(lambda s: s.get("category") == "processes" and len(s.get("rows", [])) == 5)
            check(s.get("category") == "processes", f"3 pressed right after opening goes to the third section ({s.get('category')})")
            if s.get("category") != "processes":
                call("admin", "view", "processes")
                key("KEY_P", "KEY_LEFTALT")
                wait(lambda s: len(s.get("rows", [])) == 5)

            def name():
                return (st().get("selected") or ["", "", "", "", "", ""])[5]

            key("KEY_DOWN")
            key("KEY_DOWN")
            check(name() == "sleeper-2", f"two arrows down: the third process ({name()})")
            order(4, 3, 1, 0, 2)
            wait(lambda s: s.get("rows", [[""] * 6])[0][5] == "sleeper-4")
            check(name() == "sleeper-2", f"the list is sorted anew: the same process is selected ({name()})")
            shot("processes")

            key("KEY_F2")                                  # SIGKILL: "CONFIRM?"
            order(2, 0, 1, 3, 4)
            time.sleep(0.2)
            key("KEY_UP")                                  # another row before the answer
            other = name()
            key("KEY_F2")
            time.sleep(1.5)
            check(all(k.poll() is None for k in kids), f"asked about sleeper-2 and answered with {other} selected: nothing is ended")
            time.sleep(3.5)                                # the question goes away
            order(0, 1, 2, 3, 4)
            wait(lambda s: s.get("rows", [[""] * 6])[0][5] == "sleeper-0")
            while name() != "sleeper-1":
                key("KEY_DOWN" if name() in ("", "sleeper-0") else "KEY_UP")
            key("KEY_F2")
            order(1, 0, 2, 3, 4)
            wait(lambda s: s.get("rows", [[""] * 6])[0][5] == "sleeper-1", 2.4)
            key("KEY_F2")
            time.sleep(2)
            ended = [i for i, k in enumerate(kids) if k.poll() is not None]
            check(ended == [1], f"asked about sleeper-1 and answered after the list was sorted anew: sleeper-1 is ended, no other ({ended})")

            order(0, 2, 3, 4)
            wait(lambda s: len(s.get("rows", [])) == 4)
            check(name() == "", f"the ended process has left the list: nothing is selected ({name()!r})")
            key("KEY_P", "KEY_LEFTALT")                    # the action ran in the LOG shell, which has the keyboard
            key("KEY_DOWN")
            check(name() == "sleeper-0", f"the arrow goes on from its place ({name()})")

            # the divider: where 0.21 says it is, and it follows the pointer
            avail, right = 1568 - 190 - 18, 0.21
            x, y = 176 + 190 + 9 + avail * (1 - right) + 4, 600
            wl.wayfire_call(env, "stipc/move_cursor", {"x": x, "y": y})
            time.sleep(0.3)
            wl.wayfire_call(env, "stipc/feed_button", {"combo": "BTN_LEFT", "mode": "press"})
            for step in range(1, 9):
                wl.wayfire_call(env, "stipc/move_cursor", {"x": x - 17 * step, "y": y})
                time.sleep(0.05)
            wl.wayfire_call(env, "stipc/feed_button", {"combo": "BTN_LEFT", "mode": "release"})
            time.sleep(0.8)
            got = layout().get("rightFrac", 0)
            check(abs(got - (right + 136 / avail)) < 0.01, f"the shells at 21% are shown at 21%, and dragging changes them from there ({got})")
            shot("divider")
            call("launcher", "close")
    finally:
        for k in kids:
            if k.poll() is None:
                k.terminate()
            k.wait(5)
    print("all right" if not fails else f"{len(fails)} failed")
    return bool(fails)


if __name__ == "__main__":
    sys.exit(main())
