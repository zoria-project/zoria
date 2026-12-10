"""RAVEN in the shell (ROADMAP 27; services/Raven.qml, modules/panels/RavenPanel.qml) in a private labwc session, with a
second RAVEN (the engine alone, "birch") standing in for another computer. Everything is on this machine's loopback: a
test session's RAVEN serves and announces there only. Off, no port is open; on, the two find each other; a file comes in
after the six digits and ACCEPT; a file goes out from "Send with RAVEN…".

    python3 tests/raven_session.py
"""
import json
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402
from test_raven import Bird, free_port  # noqa: E402

SHOTS = ROOT / ".work/shots"
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def listening(port):
    with socket.socket() as s:
        s.settimeout(0.5)
        return s.connect_ex(("127.0.0.1", port)) == 0


def main():
    subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "raven"], check=True)
    SHOTS.mkdir(parents=True, exist_ok=True)
    tmp = Path(tempfile.mkdtemp(prefix="revish-raven-"))
    port, discover = free_port(), free_port(socket.SOCK_DGRAM)
    inbox = tmp / "inbox"
    gift = tmp / "gift.txt"
    gift.write_text("from the other computer\n")
    mine = tmp / "report.txt"
    mine.write_text("from this computer\n")
    birch = None
    try:
        with session("STANDARD", extra={"config.ravenDir": str(inbox), "config.ravenName": "alder"},
                     env_extra={"REVISH_RAVEN_PORT": str(port), "REVISH_RAVEN_DISCOVER": f"127.255.255.255:{discover}"}) as env:
            def call(*a):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

            def st():
                try:
                    return json.loads(call("raven", "state") or "{}")
                except ValueError:
                    return {}

            def wait(cond, seconds=25):
                t0 = time.time()
                while time.time() - t0 < seconds:
                    s = st()
                    if cond(s):
                        return s
                    time.sleep(0.3)
                return st()

            s = st()
            check(s.get("on") is False and not s.get("running") and not listening(port), "switched off: nothing runs and no port is open")
            call("action", "setting", "config.ravenOn", "true")
            s = wait(lambda s: s.get("running") and s.get("me"))
            check(s.get("running") and s["me"]["name"] == "alder" and s["me"]["port"] == port and listening(port), f"switched on: it serves ({(s.get('me') or {}).get('port')})")

            birch = Bird(tmp, "birch", free_port(), discover)
            s = wait(lambda s: [p["name"] for p in s.get("peers", [])] == ["birch"])
            check([p["name"] for p in s.get("peers", [])] == ["birch"] and s["peers"][0]["known"] is False, "the other computer shows up, not met yet")

            # in: birch sends; it has not met us, so it compares the digits first, then we are asked
            birch.cmd(cmd="send", addr=f"127.0.0.1:{port}", paths=[str(gift)])
            confirm = birch.until("confirm")
            birch.cmd(cmd="proceed", id=confirm["id"])
            s = wait(lambda s: len(s.get("offers", [])) == 1)
            offer = (s.get("offers") or [{}])[0]
            check(offer.get("from") == "birch" and offer.get("code") == confirm["code"] and offer.get("known") is False and not inbox.exists(),
                  f"an offer waits for an answer, with the same six digits as on the other side ({offer.get('code')}); nothing is written yet")
            time.sleep(1.2)
            subprocess.run(["grim", str(SHOTS / "raven-offer.png")], env=env, check=True)
            call("raven", "accept", offer.get("id", ""))
            check(wait(lambda s: (inbox / "gift.txt").exists()) and (inbox / "gift.txt").read_text() == "from the other computer\n", "ACCEPT: the file is in the inbox, whole")

            # out: "Send with RAVEN…" on a file, then the computer it goes to
            call("raven", "offer", str(mine))
            s = wait(lambda s: s.get("pending") == [str(mine)])
            check(s.get("pending") == [str(mine)], "Send with RAVEN…: the file waits for a computer to be picked")
            time.sleep(1.0)
            subprocess.run(["grim", str(SHOTS / "raven-send.png")], env=env, check=True)
            call("raven", "sendTo", "birch")
            their = birch.until("offer")
            check(their["from"] == "alder" and their["known"] is True and st().get("confirms") == [], "it is offered to them; no digits again, the two have met")
            birch.cmd(cmd="accept", id=their["id"])
            got = Path(birch.until("done")["paths"][0])
            check(got.read_text() == "from this computer\n" and wait(lambda s: any(t["state"] == "done" and t["way"] == "out" for t in s.get("transfers", []))),
                  "and arrives there, whole; the panel says done")

            # a folder, whole: it arrives as a folder of its own, named in the panel, and OPEN opens it (not the inbox)
            album = tmp / "Photos"
            (album / "2024").mkdir(parents=True)
            (album / "2024" / "a.txt").write_text("a\n")
            (album / "b.txt").write_text("b\n")
            birch.cmd(cmd="send", addr=f"127.0.0.1:{port}", paths=[str(album)])
            s = wait(lambda s: any(any("Photos/" in f.get("name", "") for f in o.get("files", [])) for o in s.get("offers", [])))
            offer = next((o for o in s.get("offers", []) if any("Photos/" in f.get("name", "") for f in o.get("files", []))), {})
            call("raven", "accept", offer.get("id", ""))
            s = wait(lambda s: any(t.get("folder") and t["state"] == "done" for t in s.get("transfers", [])))
            t = next((t for t in s.get("transfers", []) if t.get("folder")), {})
            check((inbox / "Photos" / "2024" / "a.txt").read_text() == "a\n" if (inbox / "Photos" / "2024" / "a.txt").exists() else False,
                  "a folder sent whole lands as a folder, with its own folders")
            check(t.get("label", "").startswith("Photos from birch") and t.get("paths") == [str(inbox / "Photos")], f"the panel names the folder, not its files ({t.get('label')})")

            call("action", "setting", "config.ravenOn", "false")
            check(wait(lambda s: not s.get("running"), 10).get("running") is False and not listening(port), "switched off again: the port is closed")
    finally:
        if birch:
            birch.close()
    print("raven: all good" if not fails else f"raven: {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
