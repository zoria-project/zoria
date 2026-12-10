#!/usr/bin/env python3
"""RAVEN's drive switched on from the shell (ROADMAP 27; services/RavenDrive.qml), in a private labwc session.

    python3 tests/raven_drive.py

Settings → RAVEN "the drive" on: the shell starts RAVEN's own Syncthing (scripts/raven-sync.sh) in the session's own
state folder, on the loopback only and not announced (REVISH_SYNC_LISTEN, REVISH_SYNC_ANNOUNCE: nothing reaches the
network); the panel's line says it runs; ADD A PHONE makes the QR code of this computer's id (an SVG). Then pairing
through RAVEN: a second RAVEN ("birch", the engine alone, a made-up drive id) offers to share the drive, the offer is
accepted, birch hears this computer's drive id and this computer's drive knows birch's. Off stops it.
Skipped without syncthing or qrencode. Picture: .work/shots/raven-drive.png.
"""
import json
import re
import tempfile
import shutil
import socket
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402
from test_raven import Bird  # noqa: E402

SHOTS = ROOT / ".work/shots"


def free_port(kind=socket.SOCK_STREAM):
    s = socket.socket(socket.AF_INET, kind)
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
    subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "raven"], check=True)
    port, discover = free_port(), free_port(socket.SOCK_DGRAM)
    extra = {"REVISH_SYNC_LISTEN": f"tcp://127.0.0.1:{free_port()}", "REVISH_SYNC_ANNOUNCE": "false",
             "REVISH_RAVEN_PORT": str(port), "REVISH_RAVEN_DISCOVER": f"127.255.255.255:{discover}"}
    tmp = Path(tempfile.mkdtemp(prefix="revish-ravendrive-"))
    birch = None
    with session("STANDARD", {"config.ravenName": "alder", "config.ravenDir": str(tmp / "inbox")}, env_extra=extra) as env:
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
        # pairing through RAVEN, without typing an id: birch (another computer, its drive id made up) offers the drive
        # a real device id (Syncthing checks its check letters), made in a folder of the test's own
        gen = subprocess.run(["syncthing", "generate", f"--home={tmp / 'birch-sync'}"], capture_output=True, text=True)
        theirs = re.search(r"([A-Z2-7]{7}(?:-[A-Z2-7]{7}){7})", gen.stdout + gen.stderr).group(1)
        ipc("action", "setting", "config.ravenOn", "true")
        time.sleep(4)
        birch = Bird(tmp, "birch", free_port(), discover)
        birch.cmd(cmd="drive", addr=f"127.0.0.1:{port}", id=theirs)
        confirm = birch.until("confirm")
        birch.cmd(cmd="proceed", id=confirm["id"])
        offer = {}
        for _ in range(40):
            time.sleep(0.5)
            try:
                offer = next((o for o in json.loads(ipc("raven", "state") or "{}").get("offers", []) if o.get("kind") == "drive"), {})
            except ValueError:
                offer = {}
            if offer:
                break
        check(offer.get("from") == "birch" and offer.get("code") == confirm["code"], f"birch's offer to share the drive waits, with the six digits ({offer.get('code')})")
        time.sleep(1)
        subprocess.run(["grim", str(SHOTS / "raven-drive-offer.png")], env=env)
        ipc("raven", "accept", offer.get("id", ""))
        heard = birch.until("drive", timeout=30)
        check(heard.get("drive") == s.get("id") or (heard.get("drive") and len(heard["drive"]) == 63), f"birch hears this computer's drive id ({heard.get('drive', '')[:15]}…)")
        known = []
        for _ in range(20):
            time.sleep(1)
            st = subprocess.run(["sh", str(ROOT / "scripts/raven-sync.sh"), "state"], env=env, capture_output=True, text=True).stdout
            try:
                known = [d.get("id") for d in json.loads(st).get("devices", [])]
            except ValueError:
                known = []
            if theirs in known:
                break
        check(theirs in known, f"and this computer's drive knows birch's ({len(known)} device(s))")
        birch.close()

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
