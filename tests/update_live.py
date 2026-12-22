#!/usr/bin/env python3
"""A package update under a running shell, in place as pacman does it. A fresh start says nothing about that: release 15
loaded in every test and failed on the user's screen, because the shell loaded while only half of its files were new.

    from the last release (the newest tag, or the commit given) to this checkout, with the touch that the package's
        post_upgrade gives it at the end: the shell ends up with the new files
    this version, installed: it waits until the files are still, then loads once, and never fails on the way

    python3 tests/update_live.py [COMMIT]
"""
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from shots import ROOT, fixed_apps  # noqa: E402
from wsession import session  # noqa: E402

PARTS = ["shell.qml", "app.qml", "modules", "components", "services", "config", "assets", "presets", "scripts", "integrations"]


failures = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures.append(what)


def put(tree):                                                                 # this checkout's files, in the package's order
    subprocess.run(["rsync", "-a", "--delete", *[str(ROOT / p) for p in PARTS if (ROOT / p).exists()], str(tree)], check=True)


def last_release():
    git = ["git", "-C", str(ROOT)]
    if sys.argv[1:]:
        return sys.argv[1]
    here = subprocess.run([*git, "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
    tags = subprocess.run([*git, "for-each-ref", "--sort=-creatordate", "--format=%(refname:short) %(*objectname)", "refs/tags"], capture_output=True, text=True).stdout.splitlines()
    return next((t.split()[0] for t in tags if t.split()[-1] != here), "")


def shell(env, tmp, name, tree, **more):
    """Starts the shell of `tree`; gives what it said about loading so far, and a wait for its next last word on it."""
    log = Path(tmp) / f"{name}.log"
    process = wl.own_shell(env, subprocess.Popen(["qs", "-p", str(tree)], env={**env, **more}, stdout=log.open("w"), stderr=subprocess.STDOUT))

    def said():
        return ["Loaded" if "Configuration Loaded" in ln else "Failed" for ln in log.read_text(errors="replace").splitlines()
                if "Configuration Loaded" in ln or "Failed to load configuration" in ln]

    def settled(after, secs, still=2):                                         # once nothing new was said for `still` seconds
        t0 = last = time.time()
        n = after
        while time.time() - t0 < secs and (n == after or time.time() - last < still):
            time.sleep(0.2)
            if len(said()) != n:
                n, last = len(said()), time.time()
        return said()[after:]
    return process, said, settled


def main():
    old = last_release()
    with tempfile.TemporaryDirectory(prefix="zoria-upd-") as tmp, session("GHOST", env_extra=fixed_apps(tmp)) as env:
        if old:
            git = ["git", "-C", str(ROOT)]
            tree = Path(tmp) / "old"
            tree.mkdir()
            have = [p for p in PARTS if subprocess.run([*git, "cat-file", "-e", f"{old}:{p}"], capture_output=True).returncode == 0]
            files = subprocess.run([*git, "archive", old, *have], capture_output=True, check=True).stdout
            subprocess.run(["tar", "-x", "-C", str(tree)], input=files, check=True)
            (tree / "bin").symlink_to(ROOT / "bin")
            process, said, settled = shell(env, tmp, "old", tree)
            check(settled(0, 40)[-1:] == ["Loaded"], f"the shell of {old} runs")
            put(tree)
            time.sleep(3)
            subprocess.run(["touch", "-c", "-r", str(tree / "shell.qml"), str(tree / "shell.qml")], check=True)      # packaging/arch/zoria.install
            settled(len(said()), 12)
            check(said()[-1] == "Loaded" and len(said()) > 1, f"and has this version's files after the update ({said()})")
            process.terminate()
            process.wait(10)
        else:
            print("no earlier release here: nothing to update from")
        tree = Path(tmp) / "new"
        tree.mkdir()
        put(tree)
        (tree / "bin").symlink_to(ROOT / "bin")
        process, said, settled = shell(env, tmp, "new", tree, ZORIA_TEST_INSTALLED="1")
        check(settled(0, 40) == ["Loaded"], "this version runs as an installed one")
        gone = tree / "components/ScanLight.qml"                               # an update caught half way: one file is not there yet
        gone.rename(tree / "components/ScanLight.later")
        for f in ("components/GhostScan.qml", "shell.qml"):                    # replaced, not written into: a new file under the old name
            (tree / (f + ".new")).write_text((tree / f).read_text() + "\n")
            (tree / (f + ".new")).rename(tree / f)
        time.sleep(2.5)
        half = said()
        (tree / "components/ScanLight.later").rename(gone)
        now = settled(len(half), 20, 4)
        check(half == ["Loaded"], f"half way it loads nothing ({half})")
        check(now == ["Loaded"], f"then it loads once, and well ({now})")
        process.terminate()
    print("update: all good" if not failures else f"update: {len(failures)} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
