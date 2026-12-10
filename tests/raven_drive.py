#!/usr/bin/env python3
"""RAVEN's drive switched on from the shell (ROADMAP 27; services/RavenDrive.qml), in a private labwc session.

    python3 tests/raven_drive.py

Settings → RAVEN "the drive" on: the shell starts RAVEN's own Syncthing (scripts/raven-sync.sh) in the session's own
state folder, on the loopback only and not announced (REVISH_SYNC_LISTEN, REVISH_SYNC_ANNOUNCE: nothing reaches the
network); the panel's line says it runs; ADD A PHONE makes the QR code of this computer's id (an SVG); off stops it.
Skipped without syncthing or qrencode. Picture: .work/shots/raven-drive.png.
"""
import json
import shutil
import socket
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402

SHOTS = ROOT / ".work/shots"


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


def main():
    if not (shutil.which("syncthing") and shutil.which("qrencode") and shutil.which("jq")):
        print("SKIP  syncthing, qrencode or jq is not installed")
        return 0
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what, flush=True)
        if not ok:
            fails.append(what)

    SHOTS.mkdir(parents=True, exist_ok=True)
    extra = {"REVISH_SYNC_LISTEN": f"tcp://127.0.0.1:{free_port()}", "REVISH_SYNC_ANNOUNCE": "false"}
    with session("STANDARD", env_extra=extra) as env:
        def ipc(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def state():
            ipc("raven", "driveState")
            time.sleep(1.5)                          # the state is read by a process; the next call has it
            try:
                return json.loads(ipc("raven", "driveState") or "{}")
            except ValueError:
                return {}

        time.sleep(5)
        check(state().get("on") is False, "the drive is off to start with")
        ipc("action", "setting", "config.ravenDrive", "true")
        s = {}
        for _ in range(30):
            time.sleep(1)
            s = state()
            if s.get("running"):
                break
        check(s.get("running") is True, f"switched on, RAVEN's Syncthing runs ({s})")
        check("folder" in s.get("summary", ""), f"the panel's line says what it holds ({s.get('summary')})")
        home = Path(env["XDG_STATE_HOME"]) / "revish/raven-sync"
        check(home.is_dir() and not (Path.home() / ".config/syncthing/raven").exists(), "in the session's own state folder")
        ipc("raven", "drivePhone")
        time.sleep(3)
        s = state()
        qr = Path(s.get("qr", "") or "/nonexistent")
        check(qr.is_file() and qr.read_text().lstrip().startswith(("<?xml", "<svg")), f"ADD A PHONE makes the QR code ({qr})")
        ipc("action", "run", "panel:raven")
        time.sleep(3)
        subprocess.run(["grim", str(SHOTS / "raven-drive.png")], env=env)
        ipc("action", "setting", "config.ravenDrive", "false")
        for _ in range(20):
            time.sleep(1)
            s = state()
            if not s.get("running"):
                break
        check(s.get("running") is False, "switched off, it is stopped")
        pid = home / "pid"
        if pid.exists():                             # never leave a Syncthing behind, whatever happened above
            subprocess.run(["sh", str(ROOT / "scripts/raven-sync.sh"), "stop"], env=env, capture_output=True)
    print("PASS" if not fails else "FAIL")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
