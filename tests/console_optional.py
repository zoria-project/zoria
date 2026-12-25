"""The shell on a computer without the optional qmltermwidget package: it starts all the same, and the drop-down console
says what it needs, holds no key and goes away again. With the package the console is a terminal with your shell.

    python3 tests/console_optional.py [without | with]
"""
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from shots import ROOT  # noqa: E402
from wsession import ipc, session  # noqa: E402

MODULE = Path("/usr/lib/qt6/qml/QMLTermWidget")
# the shell sees an empty folder in the module's place (a mount of its own); an ipc call goes straight to the real qs
HIDE = """#!/bin/sh
case " $* " in *" ipc "*) exec "{qs}" "$@" ;; esac
exec unshare --user --map-current-user --mount --keep-caps sh -c 'mount -t tmpfs none "$0" && exec setpriv --ambient-caps -all --inh-caps -all "$@"' "{module}" "{qs}" "$@"
"""
SHOTS = ROOT / ".work/shots"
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
        time.sleep(0.2)
    return False


def visit(name, extra, there):
    with session("GHOST", env_extra={"SHELL": "/bin/sh", "HISTFILE": "/dev/null", "ENV": "", **extra}) as env:      # never your shell's history
        log = lambda: (Path(env["ZORIA_WORK"]) / "qs2.log").read_text(errors="replace")
        up = lambda: ipc(env, "inspect").startswith("{")
        check(up() and "Failed to load configuration" not in log(), f"{name}: the shell starts")
        if not up():
            print("\n".join(ln for ln in log().splitlines() if "ERROR" in ln)[:800])
            return
        typed = Path(env["ZORIA_WORK"]) / "typed"

        def write(words):
            subprocess.run(["wtype", "-d", "20", words, "-k", "Return"], env=env)

        ipc(env, "run", "ui:console")
        time.sleep(1.5)
        SHOTS.mkdir(parents=True, exist_ok=True)
        subprocess.run(["grim", str(SHOTS / f"console-{name}.png")], env=env)
        write(f"echo here > {typed}")
        check(wait(typed.exists, 6) if there else not wait(typed.exists, 2), f"{name}: " + ("your shell runs in the console and hears the keys" if there else "nothing runs in it"))
        check(("module \"QMLTermWidget\"" in log()) != there, f"{name}: the log " + ("has no word of a missing module" if there else "names the missing module"))
        ipc(env, "run", "ui:console")
        time.sleep(0.8)
        check(up() and "Failed to load configuration" not in log(), f"{name}: it closes, and the shell runs on")
        if there:
            typed.unlink(missing_ok=True)
            ipc(env, "run", "ui:console")                              # the second visit finds the same shell, and its keys
            time.sleep(1)
            write(f"echo again > {typed}")
            check(wait(typed.exists, 6), f"{name}: the next visit goes on where the last one stopped")


def main():
    want = sys.argv[1:] or ["without", "with"]
    if "without" in want:
        with tempfile.TemporaryDirectory(prefix="zoria-noterm-") as d:
            path = os.environ.get("PATH", os.defpath)
            if MODULE.exists():
                (Path(d) / "qs").write_text(HIDE.format(qs=shutil.which("qs"), module=MODULE))
                (Path(d) / "qs").chmod(0o755)
                path = f"{d}:{path}"
            visit("without", {"PATH": f"{wl.TEST_BIN}:{path}"}, False)
    if "with" in want:
        if MODULE.exists():
            visit("with", {}, True)
        else:
            print("qmltermwidget is not installed: the console with it was not tried")
    print("console: all good" if not failures else f"console: {len(failures)} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
