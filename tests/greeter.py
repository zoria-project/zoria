#!/usr/bin/env python3
"""The ZORIA greeter (greeter/), started the way greetd starts it (greeter/start.sh: a labwc of its own, the greeter in
it), in a private headless labwc, talking to tests/mock_greetd.py instead of greetd. No PAM, no real account.

    python3 tests/greeter.py

A wrong password is refused and said so; the right one asks greetd to start the first session (ZORIA's own come first)
with the session's environment, the greeter quits and its labwc goes with it; the next start remembers the user and the
session. Pictures: .work/shots/greeter-<n>.png.
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests/shim"))                 # sddm, through bin/zoria-helper
SHOTS = ROOT / ".work/shots"


def wait(cond, timeout=20):
    t0 = time.time()
    while time.time() - t0 < timeout:
        if cond():
            return True
        time.sleep(0.3)
    return False


def requests(log):
    return [json.loads(line) for line in log.read_text().splitlines()] if log.exists() else []


def start(work, look, env_extra=None):
    """greeter/start.sh in a private runtime dir; returns (process, env with WAYLAND_DISPLAY)."""
    run = work / "run"
    run.mkdir(mode=0o700, exist_ok=True)
    env = {k: v for k, v in os.environ.items() if not k.startswith(("REVISH_", "ZAIAC_")) and k not in ("WAYLAND_DISPLAY", "DISPLAY", "HYPRLAND_INSTANCE_SIGNATURE", "WAYFIRE_SOCKET",
                                                             "DBUS_SESSION_BUS_ADDRESS", "LABWC_PID", "XDG_SESSION_ID")}
    env.update(XDG_RUNTIME_DIR=str(run), XDG_STATE_HOME=str(work / "state"), XDG_CONFIG_HOME=str(work / "config"),
               WLR_BACKENDS="headless", WLR_RENDERER="pixman", WLR_HEADLESS_OUTPUTS="1", WLR_LIBINPUT_NO_DEVICES="1",
               XKB_DEFAULT_LAYOUT="us", GREETD_SOCK=str(work / "greetd.sock"), ZORIA_GREETER_LOOK=str(look),
               ZORIA_GREETER_SESSIONS=str(work / "sessions"), ZORIA_GREETER_PASSWD=str(work / "passwd"), ZORIA_GREETER_DRY="1", TZ="UTC")
    env.update(env_extra or {})
    for old in run.glob("wayland-*"):
        old.unlink()
    proc = subprocess.Popen(["sh", str(ROOT / "greeter/start.sh")], env=env, stdout=open(work / "greeter.log", "a"),
                            stderr=subprocess.STDOUT, start_new_session=True)
    name = ""
    if wait(lambda: any(not p.name.endswith(".lock") for p in run.glob("wayland-*"))):
        name = sorted(p.name for p in run.glob("wayland-*") if not p.name.endswith(".lock"))[0]
    if not name:
        raise RuntimeError("the greeter's labwc gave no display:\n" + (work / "greeter.log").read_text(errors="replace")[-2000:])
    env["WAYLAND_DISPLAY"] = name
    subprocess.run(["wlr-randr", "--output", "HEADLESS-1", "--custom-mode", "1280x720"], env=env, capture_output=True)
    time.sleep(4)                                                  # Quickshell up, users and sessions read
    subprocess.run(["wtype", "-k", "End"], env=env)                # a new virtual keyboard's first key can be lost: spend it
    time.sleep(0.5)
    return proc, env


def shot(env, n):
    out = SHOTS / f"greeter-{n}.png"
    subprocess.run(["grim", str(out)], env=env)
    return out


def typed(env, text, enter=True):
    subprocess.run(["wtype", text] + (["-k", "Return"] if enter else []), env=env)
    time.sleep(1.5)


def main():
    fails = []

    def check(ok, what):
        print(("ok   " if ok else "FAIL ") + what)
        if not ok:
            fails.append(what)

    import sddm
    SHOTS.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix="zoria-greeter-"))
    mock = None
    try:
        (work / "passwd").write_text("root:x:0:0::/root:/bin/bash\ntester:x:1000:1000:Tester:/home/tester:/bin/bash\n"
                                     "nobody:x:65534:65534::/:/usr/bin/nologin\nsvc:x:1001:1001::/:/usr/bin/nologin\n")
        (work / "sessions").mkdir()
        for comp in ("hyprland", "wayfire"):
            text = (ROOT / f"integrations/sessions/zoria-{comp}.desktop").read_text().replace("@ROOT@", str(ROOT))
            (work / "sessions" / f"zoria-{comp}.desktop").write_text(text)
        (work / "sessions/plasma.desktop").write_text("[Desktop Entry]\nName=Plasma (Wayland)\nExec=/usr/bin/startplasma-wayland\nDesktopNames=KDE\n")
        (work / "card.conf").write_text(sddm.conf("CIRRUS"))
        (work / "console.conf").write_text(sddm.conf("TERMINAL"))
        log = work / "greetd.log"
        mock = subprocess.Popen([sys.executable, str(ROOT / "tests/mock_greetd.py"), str(work / "greetd.sock"), str(log)])
        wait(lambda: (work / "greetd.sock").exists(), 5)

        proc, env = start(work, work / "card.conf")
        check(proc.poll() is None, "greeter/start.sh starts labwc with the greeter in it")
        shot(env, 1)
        typed(env, "wrong-pass")
        reqs = requests(log)
        check([r["type"] for r in reqs][:1] == ["create_session"] and reqs[0].get("username") == "tester",
              "the only person who can log in is filled in, and a login asks greetd for their session")
        check(any(r.get("response") == "wrong-pass" for r in reqs), "the password typed is the answer to greetd's question")
        shot(env, 2)
        check(proc.poll() is None, "a wrong password leaves the greeter up")
        typed(env, "test-pass")
        reqs = requests(log)
        starts = [r for r in reqs if r["type"] == "start_session"]
        check(len(starts) == 1, "the right password starts a session")
        if starts:
            cmd, envs = starts[0].get("cmd", []), starts[0].get("env", [])
            check(cmd == [f"{ROOT}/greeter/session.sh", "zoria-hyprland"], f"ZORIA's own session comes first: {cmd}")
            check(not any(" " in w or "'" in w or '"' in w for w in cmd), "in words greetd's sh can take as they are")
            check("XDG_CURRENT_DESKTOP=hyprland" in envs and "XDG_SESSION_TYPE=wayland" in envs, f"with its desktop names {envs}")
        check(wait(lambda: proc.poll() is not None, 10), "the greeter quits and its labwc goes with it")
        remembered = list((work / "state").rglob("last.json"))
        saved = json.loads(remembered[0].read_text()) if remembered else {}
        check(saved == {"user": "tester", "session": "zoria-hyprland"}, f"it remembers who and what {saved}")

        proc, env = start(work, work / "console.conf")
        shot(env, 3)
        subprocess.run(["wtype", "-k", "F1"], env=env)              # the next session: Wayfire
        time.sleep(0.8)
        typed(env, "test-pass")
        starts = [r for r in requests(log) if r["type"] == "start_session"]
        check(len(starts) == 2 and starts[-1]["cmd"][-1] == "zoria-wayfire",
              "the next start has the user filled in, and F1 picks the next session")
        check(wait(lambda: proc.poll() is not None, 10), "and logs in")
        text = (work / "greeter.log").read_text(errors="replace")
        bad = [line for line in text.splitlines() if ("WARN" in line or "ERROR" in line) and ("greeter/" in line or "qml" in line.lower())]
        check(not bad, "no QML warning" + "".join("\n       " + line[:200] for line in bad[:6]))
    finally:
        if mock:
            mock.terminate()
        subprocess.run(["pkill", "-f", f"labwc -C {ROOT}/greeter/labwc"], capture_output=True)
        shutil.copy(work / "greeter.log", SHOTS / "greeter.log") if (work / "greeter.log").exists() else None
        shutil.copy(work / "greetd.log", SHOTS / "greetd-requests.log") if (work / "greetd.log").exists() else None
        shutil.rmtree(work, ignore_errors=True)

    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
