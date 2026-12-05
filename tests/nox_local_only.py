"""NOX runs on local models only (PRESETS D45) in a private labwc session: an address that is not on this machine or the
user's network gets nothing; the way out is three screens in a row, each answering only for itself, any of them
cancelling; it is no setting; it survives a reload of the shell and is taken back with one click. The address used
here does not exist (provider.example): nothing can be sent anywhere.

    python3 tests/nox_local_only.py
"""
import json
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402

SHOTS = ROOT / ".work/shots"
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def main():
    if not (ROOT / "bin/revish-nox").exists():
        subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--only", "nox"], check=True)
    SHOTS.mkdir(parents=True, exist_ok=True)
    with session("STANDARD", extra={"config.noxServer": "http://provider.example:9"}, env_extra={"REVISH_NOX_ONLY_SERVER": "1"}) as env:
        def call(*a):
            return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        def state():
            try:
                return json.loads(call("nox", "state") or "{}")
            except ValueError:
                return {}

        def wait(cond, seconds=30):
            t0 = time.time()
            while time.time() - t0 < seconds:
                s = state()
                if cond(s):
                    return s
                time.sleep(0.3)
            return state()

        call("panel", "open", "nox")
        call("nox", "send", "hello")
        s = wait(lambda s: s.get("blocked"))
        check(s.get("blocked") and s.get("to") == "provider.example" and not s.get("external") and "local models only" in s.get("error", ""),
              f"an address that is not local: nothing is sent, and it says why ({s.get('to')}, {s.get('error', '')[:50]!r})")
        check(call("action", "setting", "config.noxExternal", "true") == "false" and not state().get("external"), "the override is no setting")

        call("nox", "overrideConfirm", "1")
        check(state().get("overrideStep") == 0, "a confirmation with no question open does nothing")
        call("nox", "overrideBegin")
        call("nox", "overrideConfirm", "3")
        call("nox", "overrideConfirm", "2")
        check(state().get("overrideStep") == 1, "the screens answer only in their order")
        time.sleep(0.8)
        subprocess.run(["grim", str(SHOTS / "nox-override-1.png")], env=env, check=True)
        call("nox", "overrideConfirm", "1")
        call("nox", "overrideCancel")
        s = state()
        check(s.get("overrideStep") == 0 and not s.get("external"), "cancelling on the second leaves everything local")
        call("nox", "overrideBegin")
        call("nox", "overrideConfirm", "1")
        call("nox", "overrideConfirm", "2")
        check(state().get("overrideStep") == 3 and not state().get("external"), "two confirmations are not yet the override")
        time.sleep(0.8)
        subprocess.run(["grim", str(SHOTS / "nox-override-3.png")], env=env, check=True)
        call("nox", "overrideConfirm", "3")
        s = state()
        check(s.get("external") and s.get("overrideStep") == 0, "the third one is")
        call("nox", "send", "hello again")
        s = wait(lambda s: s.get("blocked") is False and s.get("to") == "provider.example", 40)
        check(s.get("blocked") is False and s.get("to") == "provider.example", "after it the engine may use that address, and says where requests go")
        time.sleep(1)
        subprocess.run(["grim", str(SHOTS / "nox-external.png")], env=env, check=True)

        call("action", "run", "reload")
        time.sleep(5)
        s = wait(lambda s: "external" in s, 30)
        check(s.get("external") is True, "the override is still there after the shell reloads")
        call("nox", "backToLocal")
        check(state().get("external") is False, "BACK TO LOCAL takes it back in one click")
        call("nox", "send", "hello")
        s = wait(lambda s: s.get("blocked"))
        check(s.get("blocked") is True, "and nothing is sent again")
        journal = (Path(env["XDG_STATE_HOME"]) / "revish/nox/journal.md").read_text()
        check("external inference allowed (the three confirmations)" in journal and "back to local models only" in journal, "both are in the journal")
    print("nox local only: all good" if not fails else f"nox local only: {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
