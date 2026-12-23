"""Two things Wayfire does for ZORIA (ROADMAP 230), in private sessions: a program in a sandbox is not told of the screen, the
windows or the clipboard behind its back.

    python3 tests/wayfire_guard.py
"""
import os
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from shots import ROOT  # noqa: E402
from wsession import session  # noqa: E402

XML = "/usr/share/wayland-protocols/staging/security-context/security-context-v1.xml"
failures = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        failures.append(what)


def told(env):
    out = subprocess.run(["wayland-info"], env=env, capture_output=True, text=True, timeout=20).stdout
    return {line.split("'")[1] for line in out.splitlines() if line.startswith("interface: '")}


def build(work):
    for kind, name in (("client-header", "security-context.h"), ("private-code", "security-context.c")):
        subprocess.run(["wayland-scanner", kind, XML, str(work / name)], check=True)
    subprocess.run(["cc", f"-I{work}", str(ROOT / "tests/sandboxed.c"), str(work / "security-context.c"), "-lwayland-client", "-o", str(work / "sandboxed")], check=True)


def main():
    with session("GHOST") as env:
        work = Path(env["ZORIA_WORK"])
        build(work)
        door = Path(env["XDG_RUNTIME_DIR"]) / "fenced-0"
        inside = subprocess.Popen([str(work / "sandboxed"), str(door)], env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        check(inside.stdout.readline().strip() == "open", "the compositor takes programs in a sandbox apart")
        free, fenced = told(env), told({**env, "WAYLAND_DISPLAY": str(door)})
        ini = (work / "wayfire.ini").read_text()
        named = set(ini.split("privileged_protocols = ")[1].split("\n")[0].split(","))
        check(len(free & named) >= 10 and not fenced & named, f"one is not told of {len(free & named)} things others see (left: {fenced & named})")
        check(free - named == fenced, f"and of nothing less ({free - named ^ fenced})")
        check({"wl_compositor", "wl_data_device_manager", "xdg_wm_base", "wl_seat"} <= fenced, "it still draws, listens to the keyboard and pastes")
        subprocess.run(["wl-copy", "a secret"], env=env, timeout=10)
        r = subprocess.run(["wl-paste", "--watch", "cat"], env={**env, "WAYLAND_DISPLAY": str(door)}, capture_output=True, text=True, timeout=10)
        check(r.returncode != 0 and "secret" not in r.stdout, f"the clipboard cannot be watched from there ({r.stderr.strip()[:90]})")
        r = subprocess.run(["grim", str(work / "x.png")], env={**env, "WAYLAND_DISPLAY": str(door)}, capture_output=True, text=True, timeout=10)
        check(r.returncode != 0 and not (work / "x.png").exists(), f"nor the screen pictured ({r.stderr.strip()[:90]})")
        subprocess.run(["grim", str(work / "y.png")], env=env, timeout=10)
        check((work / "y.png").exists(), "which others still can")
        inside.stdin.close()
        inside.wait(5)
    print("FAILED: " + "; ".join(failures) if failures else "all good")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
