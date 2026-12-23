#!/usr/bin/env python3
"""The launcher's list of applications (modules/launcher/Launcher.qml, readApps) in a private Wayfire session, on
application files made for the test: a stir in the data folder makes Quickshell read them all again, and the list is not
made anew for it; one that comes, is renamed or goes is in the list, or out of it, a moment later.

    python3 tests/launcher_apps.py
"""
import json
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from shots import ROOT  # noqa: E402
from wsession import session  # noqa: E402

fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def until(what, seconds=15):
    end = time.time() + seconds
    while time.time() < end:
        if what():
            return True
        time.sleep(0.1)
    return False


def main():
    with tempfile.TemporaryDirectory(prefix="zoria-apps-") as tmp:
        data = Path(tmp) / "share"
        apps, stir = data / "applications", data / "other"
        apps.mkdir(parents=True)
        stir.mkdir()

        def app(key, name):
            # as a package manager does it: written beside, then moved into place
            (Path(tmp) / "new").write_text(f"[Desktop Entry]\nType=Application\nName={name}\nExec=true\nCategories=Utility;\n")
            os.replace(Path(tmp) / "new", apps / f"{key}.desktop")

        for i in range(60):
            app(f"hare{i}", f"Hare {i:02}")
        with session("STANDARD", env_extra={"XDG_DATA_HOME": str(data), "XDG_DATA_DIRS": str(data)}) as env:
            def ipc(*a):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=20).stdout.strip()

            def known():
                return json.loads(ipc("launcher", "known") or "{}")

            def rescans():
                r = subprocess.run(["qs", "-p", str(ROOT), "log", "--rules", "quickshell.desktopentry*=true"], env=env, capture_output=True, text=True, timeout=20)
                return r.stdout.count("performing full rescan")

            ipc("launcher", "apps", "false")                # built now, not a moment later
            check(until(lambda: len(known().get("names", [])) == 60), "it has every application")
            time.sleep(1)
            made, read = known()["made"], rescans()
            for i in range(4):
                stir.chmod(0o700 if i % 2 else 0o755)       # what any program does to its own folder there
                time.sleep(0.8)
            # without this the next check would prove nothing
            check(until(lambda: rescans() >= read + 2, 5), "a stir beside them makes Quickshell read them all again")
            time.sleep(1)
            check(known()["made"] == made, f"and the list is not made anew for it ({known()['made'] - made} times)")
            app("newcomer", "Newcomer")
            check(until(lambda: "Newcomer" in known()["names"]), "one that comes is in the list")
            app("newcomer", "Renamed")
            check(until(lambda: "Renamed" in known()["names"] and "Newcomer" not in known()["names"]), "renamed, it has its new name")
            (apps / "newcomer.desktop").unlink()
            check(until(lambda: len(known()["names"]) == 60), "gone, it is out of it")
            check(known()["made"] <= made + 6, f"each made once or twice, not once for every application ({known()['made'] - made})")
    print("FAILED: " + "; ".join(fails) if fails else "all good")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
