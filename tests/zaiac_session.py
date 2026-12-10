#!/usr/bin/env python3
"""zaiacfs against a real desktop (ROADMAP 49, 77), in a private session (labwc, or the one named: wayfire, hyprland): the shell mounts it at a path of the
test's own, real windows are opened, and what is written into the files is looked for on the desktop itself, not in
the daemon's own echo.

  - a window keeps its number while others open and close, and a closed one's number is not given to the next;
  - win/N/ctl focuses and closes that window (asked of the shell afterwards), win/current follows the focus;
  - panels/KEY/ctl opens and closes a panel; pins/ pins and unpins (read back from the shell's settings);
  - tasks/: a line into `new` is a task in STRATA's checklist file, removing its file ticks it there;
  - the daemon is killed: the shell brings it back on the same mount and the windows are under the numbers they had;
  - the fish CLI against this mount, with what it refuses.

    python3 tests/zaiac_session.py [labwc|wayfire|hyprland]

On labwc a request to focus a window is not acted on (the shell asks, looks through the workspaces and gives up), so
the focus steps are skipped there and said to be; wayfire and Hyprland try them.

Nothing here joins a running desktop, and the mount is a folder of the test's own, never $XDG_RUNTIME_DIR/zaiac.
Steps that cannot be tried here are printed as "skip" with the reason, and counted at the end.
"""
import json
import os
import shutil
import signal
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
KIND = (sys.argv[1] if len(sys.argv) > 1 else "labwc").lower()
if KIND == "wayfire":
    from wsession import ROOT, session  # noqa: E402
elif KIND == "hyprland":
    from hsession import ROOT, session  # noqa: E402
else:
    from lsession import ROOT, session  # noqa: E402

CLI = ROOT / "scripts/zaiac.fish"


def main():
    fails, skips = [], []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    def skip(what, why):
        print(f"skip  {what}: {why}", flush=True)
        skips.append(what)

    if not Path("/dev/fuse").exists() or not shutil.which("fusermount3"):
        print("skip  everything: needs /dev/fuse and fusermount3")
        return 0
    if not shutil.which("alacritty"):
        print("skip  everything: needs a terminal to open as test windows (alacritty)")
        return 0
    subprocess.run(["sh", str(ROOT / "scripts/build-fs.sh"), "--if-stale"], check=True)

    hold = Path(tempfile.mkdtemp(prefix="revish-zaiac-"))
    mnt = hold / "my mount"                                     # a path of our own, with a space in it
    opened = []
    try:
        with session("STANDARD", env_extra={"REVISH_FS_MOUNT": str(mnt)}) as env:
            def ipc(target, *a):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", target, *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

            def until(what, timeout=12.0, step=0.25):
                end = time.monotonic() + timeout
                while time.monotonic() < end:
                    try:
                        got = what()
                    except (OSError, ValueError):
                        got = None
                    if got:
                        return got
                    time.sleep(step)
                return None

            def read(rel):
                return (mnt / rel).read_text()

            def index():
                """win/index as {number: (app, state)}"""
                return {r.split("\t")[0]: (r.split("\t")[1], r.split("\t")[3]) for r in read("win/index").splitlines() if r}

            def number_of(app):
                return next((n for n, (a, _) in index().items() if a == app), None)

            def window(name):
                p = subprocess.Popen(["alacritty", "--title", name, "--class", name, "-e", "sleep", "600"], env=env,
                                     stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                opened.append(p)
                return p

            def sync():
                ipc("zaiacfs", "sync")
                time.sleep(0.4)

            # ---------------------------------------------------------------- the mount
            state = until(lambda: (lambda s: s if s.get("mounted") else None)(json.loads(ipc("zaiacfs", "state") or "{}")), timeout=30)
            check(bool(state) and state["mount"] == str(mnt), f"the shell mounted it where it was told ({state and state.get('mount')})")
            if not state:
                print(Path(env["REVISH_WORK"], "qs2.log").read_text(errors="replace")[-1500:])
                return 1
            check("ZAIACFS" in read("README") and str(mnt) in read("README"), "the mount answers, and says where it is")
            check(read("preset").strip() == "STANDARD", f"preset is the session's ({read('preset').strip()})")

            # ---------------------------------------------------------------- windows keep their numbers
            a = window("zaiac-alpha")
            na = until(lambda: number_of("zaiac-alpha"))
            b = window("zaiac-beta")
            nb = until(lambda: number_of("zaiac-beta"))
            c = window("zaiac-gamma")
            nc = until(lambda: number_of("zaiac-gamma"))
            check(bool(na and nb and nc) and len({na, nb, nc}) == 3, f"three windows, three numbers ({na}, {nb}, {nc})")
            check(read(f"win/{nb}/app").strip() == "zaiac-beta" and read(f"win/{nb}/title").strip() == "zaiac-beta", "a window's files say whose they are")
            a.terminate()
            gone = until(lambda: number_of("zaiac-alpha") is None)
            check(bool(gone) and number_of("zaiac-beta") == nb and number_of("zaiac-gamma") == nc,
                  f"the first is closed: the other two are where they were ({number_of('zaiac-beta')}, {number_of('zaiac-gamma')})")
            check(not (mnt / f"win/{na}").exists(), "the closed window's path is gone")
            d = window("zaiac-delta")
            nd = until(lambda: number_of("zaiac-delta"))
            check(bool(nd) and nd not in (na, nb, nc), f"a new window gets a number of its own, not the closed one's ({nd}, closed was {na})")

            # ---------------------------------------------------------------- focus and close, seen on the desktop
            def current():
                return os.readlink(mnt / "win/current") if (mnt / "win/current").is_symlink() else None

            until(lambda: current() == nd)                      # the new window has taken the focus: only then ask for another
            can_focus = KIND != "labwc"
            if can_focus:
                (mnt / f"win/{nb}/ctl").write_text("focus\n")
                check(bool(until(lambda: current() == nb)), f"win/{nb}/ctl focus: the compositor's focused window is that one (current -> {current()})")
                (mnt / f"win/{nc}/ctl").write_text("focus\n")
                focused = until(lambda: current() == nc)
                check(bool(focused) and index().get(nc, ("", ""))[1] == "focused" and index().get(nb, ("", ""))[1] != "focused",
                      "focus moved to another: current follows, and the index says which is focused")
            else:
                skip("win/N/ctl focus, and current following it", "labwc does not act on a request to focus a window; run with wayfire or hyprland")
                check(current() == nd and index().get(nd, ("", ""))[1] == "focused", f"win/current is the window the compositor focused by itself ({current()})")
            before = json.loads(ipc("action", "inspect"))["windows"]
            (mnt / f"win/{nd}/ctl").write_text("close\n")
            closed = until(lambda: number_of("zaiac-delta") is None and json.loads(ipc("action", "inspect"))["windows"] == before - 1)
            check(bool(closed) and until(lambda: d.poll() is not None, timeout=6) is not None, "win/N/ctl close: the window is gone from the desktop and its program has ended")
            try:
                (mnt / f"win/{nd}/ctl").write_text("focus\n")
                check(False, "a closed window's ctl cannot be written")
            except OSError:
                check(True, "a closed window's ctl cannot be written")

            # ---------------------------------------------------------------- panels
            panels = {r.split("\t")[0]: r.split("\t")[1] for r in read("panels/index").splitlines() if r}
            check("timer" in panels and "cfg" in panels and all(v in ("open", "closed") for v in panels.values()), f"the launcher's panels are listed ({len(panels)})")
            check(read("panels/timer/label").strip() == "HOURGLASS" and read("panels/timer/hint").strip() == "timers", "a panel's label and hint are the launcher's")
            (mnt / "panels/timer/ctl").write_text("open\n")
            sync()
            is_open = until(lambda: (sync(), read("panels/timer/state").strip() == "open")[1])
            check(bool(is_open), "panels/timer/ctl open: the shell says the panel is open")
            (mnt / "panels/timer/ctl").write_text("close\n")
            is_closed = until(lambda: (sync(), read("panels/timer/state").strip() == "closed")[1])
            check(bool(is_closed), "and closed again")

            # ---------------------------------------------------------------- pins
            def shell_pins():
                try:
                    return json.loads(ipc("action", "get", "config.dockPins"))
                except ValueError:
                    return None

            start = shell_pins() or []
            (mnt / "pins/zaiac-test-app").touch()
            pinned = until(lambda: "zaiac-test-app" in (shell_pins() or []))
            check(bool(pinned), "touch pins/ID: the shell's own list of pins has it")
            check(until(lambda: (sync(), "zaiac-test-app" in read("pins/index"))[1]) is not None, "and pins/index, written by the shell, lists it")
            os.remove(mnt / "pins/zaiac-test-app")
            unpinned = until(lambda: shell_pins() == start)
            check(bool(unpinned), f"rm pins/ID: the pins are what they were ({shell_pins()} / {start})")

            # ---------------------------------------------------------------- tasks
            duties = Path(env["XDG_STATE_HOME"]) / "revish/strata/duties.json"

            def tasks():
                try:
                    return json.loads(duties.read_text())["tasks"]
                except (OSError, ValueError, KeyError):
                    return []

            (mnt / "tasks/new").write_text("zaiac test errand 23:59\n")
            made = until(lambda: [t for t in tasks() if t["text"] == "zaiac test errand"])
            check(bool(made) and made[0]["at"] == "23:59" and not made[0]["done"], f"a line into tasks/new is a task in STRATA's checklist, with its time ({made})")
            name = until(lambda: (sync(), next((n for n in os.listdir(mnt / "tasks") if n.startswith("zaiac-test-errand.")), None))[1])
            check(bool(name), f"and it has a file of its own under tasks/ ({name})")
            if name:
                os.remove(mnt / "tasks" / name)
                ticked = until(lambda: [t for t in tasks() if t["text"] == "zaiac test errand" and t["done"]])
                check(bool(ticked), "removing the file ticks the task in the checklist")
                check(until(lambda: (sync(), name not in os.listdir(mnt / "tasks"))[1]) is not None, "and the file stays gone")

            # ---------------------------------------------------------------- the fish CLI on this mount
            if shutil.which("fish"):
                cli_env = dict(env, ZAIAC_FS=str(mnt))

                def cli(*args):
                    r = subprocess.run([str(CLI), *args], env=cli_env, capture_output=True, text=True, timeout=30)
                    return r.returncode, r.stdout, r.stderr

                rc, out, _ = cli("win", "list")
                check(rc == 0 and "zaiac-beta" in out and "zaiac-gamma" in out, "zaiac win list shows the windows that are open")
                rc, _, _ = cli("win", "focus", nb)
                if can_focus:
                    check(rc == 0 and bool(until(lambda: current() == nb)), "zaiac win focus N focuses that window")
                else:
                    check(rc == 0, "zaiac win focus N is taken (its effect is not tried on labwc)")
                rc, _, err = cli("win", "focus", "9999")
                check(rc == 1 and "no window" in err, "zaiac win focus on a number nobody has: said, and nothing done")
                rc, _, err = cli("panel", "open", "no-such-panel")
                check(rc == 1 and "no panel" in err, "zaiac panel open on no panel: said")
                rc, _, _ = cli("panel", "toggle", "timer")
                check(rc == 0 and bool(until(lambda: (sync(), read("panels/timer/state").strip() == "open")[1])), "zaiac panel toggle opens the panel")
                cli("panel", "close", "timer")
            else:
                skip("the fish CLI on the live mount", "fish is not installed")

            # ---------------------------------------------------------------- the shell reloads (a preset switch does)
            numbers = (number_of("zaiac-beta"), number_of("zaiac-gamma"))
            check(numbers == (nb, nc), f"all this while the two windows kept their numbers ({numbers})")
            loaded = json.loads(ipc("action", "inspect"))["loadedAt"]
            ipc("action", "preset", "GHOST")
            again = until(lambda: json.loads(ipc("action", "inspect") or "{}").get("loadedAt", loaded) != loaded and "ZAIACFS" in read("README"), timeout=40, step=0.5)
            if again:
                same = until(lambda: (number_of("zaiac-beta"), number_of("zaiac-gamma")) == numbers, timeout=15)
                check(bool(same), f"the shell reloaded: the windows are under the numbers they had ({number_of('zaiac-beta')}, {number_of('zaiac-gamma')})")
                e = window("zaiac-epsilon")
                ne = until(lambda: number_of("zaiac-epsilon"))
                check(bool(ne) and ne not in (na, nb, nc, nd), f"and a window opened after it gets a number nobody had ({ne})")
                (mnt / f"win/{ne}/ctl").write_text("close\n")
                until(lambda: number_of("zaiac-epsilon") is None)
            else:
                skip("window numbers across a reload of the shell", "the shell did not reload on a preset switch here")

            # ---------------------------------------------------------------- the daemon dies and comes back
            numbers = (number_of("zaiac-beta"), number_of("zaiac-gamma"))
            pids = [int(p.name) for p in Path("/proc").iterdir() if p.name.isdigit()
                    and (lambda c: b"zaiacfs" in c and str(mnt).encode() in c)((p / "cmdline").read_bytes() if (p / "cmdline").exists() else b"")]
            check(len(pids) == 1, f"one daemon serves this mount ({pids})")
            for pid in pids:
                os.kill(pid, signal.SIGKILL)
            time.sleep(0.5)
            dead = False
            try:
                os.listdir(mnt)
            except OSError:
                dead = True
            check(dead, "killed: the mount point is dead")
            back = until(lambda: "ZAIACFS" in read("README"), timeout=25, step=0.5)
            check(bool(back), "the shell brought the daemon back on the same mount by itself")
            same = until(lambda: (number_of("zaiac-beta"), number_of("zaiac-gamma")) == numbers, timeout=15)
            check(bool(same), f"and the windows are under the numbers they had ({numbers})")
            if can_focus:
                (mnt / f"win/{numbers[0]}/ctl").write_text("focus\n")
                check(bool(until(lambda: current() == numbers[0])), "a path saved before the restart still focuses its window")
            (mnt / f"win/{numbers[1]}/ctl").write_text("close\n")
            check(bool(until(lambda: number_of("zaiac-gamma") is None and c.poll() is not None)), "a path saved before the restart still closes its window")
    finally:
        for p in opened:
            if p.poll() is None:
                p.kill()
        subprocess.run(["fusermount3", "-uz", str(mnt)], stderr=subprocess.DEVNULL)
        shutil.rmtree(hold, ignore_errors=True)

    print(f"\n{len(fails)} failed, {len(skips)} skipped" + (": " + "; ".join(skips) if skips else ""))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
