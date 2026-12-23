"""Where else NOX is offered (ROADMAP 25) in a private labwc session, against the stand-in server: the launcher's "?",
Send to NOX on a right click, STRATA's summary, SONAR's and the scanner's "what is this program doing", SYSADMIN's ASK
NOX. Each has its own switch; switched off, that place sends nothing.

    python3 tests/nox_places.py
"""
import json
import os
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402
from nox_mock_server import MockLlama  # noqa: E402

fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def main():
    subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "nox"], check=True)
    tmp = Path(tempfile.mkdtemp(prefix="zoria-nox-places-"))
    (tmp / "paper.txt").write_text("a paper")
    server = MockLlama([{"content": f"answer {n}"} for n in range(1, 30)]).start()
    try:
        with session("STANDARD", extra={"config.noxServer": server.url, "config.noxWorkspace": str(tmp)}, env_extra={"ZORIA_ADMIN_PANEL": "1", "ZORIA_NOX_ONLY_SERVER": "1"}) as env:
            def call(*a):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

            def state():
                try:
                    return json.loads(subprocess.run([str(ROOT / "bin/zoria-nox"), "--state"], env=env, capture_output=True, text=True, timeout=30).stdout or "{}")
                except ValueError:
                    return {}

            def sent():
                return len(server.requests)

            def last():
                return server.requests[-1]["messages"][-1]["content"] if server.requests else ""

            def settle():
                t0 = time.time()
                while time.time() - t0 < 30 and state().get("busy"):
                    time.sleep(0.3)

            def after(n, secs=25):
                t0 = time.time()
                while time.time() - t0 < secs and sent() <= n:
                    time.sleep(0.3)
                settle()
                return sent() > n

            def off(key):
                call("action", "setting", "config." + key, "false")
                time.sleep(0.4)

            journal = Path(env["ZORIA_JOURNAL_DIR"])
            day = time.strftime("%Y-%m-%d")
            journal.mkdir(parents=True, exist_ok=True)
            (journal / f"{day}.md").write_text("wrote the tests")
            call("panel", "open", "nox")
            time.sleep(2)
            check(all(call("nox", "offered", p) == "true" for p in ("launcher", "files", "strata", "sonar", "sysadmin")), "every place offers NOX to begin with")

            n = sent()
            check(call("nox", "ask", "what is on my desktop") == "true" and after(n) and "what is on my desktop" in last(), "the launcher's ?: the question reaches the model")
            off("noxInLauncher")
            n = sent()
            check(call("nox", "ask", "again") == "false" and not after(n, 3) and call("nox", "offered", "launcher") == "false", "switched off: nothing is sent from the launcher")

            call("nox", "attachFile", str(tmp / "paper.txt"))
            time.sleep(1)
            check(state().get("attachments") == ["paper.txt"], "Send to NOX: the file waits as a chip")
            n = sent()
            subprocess.run([str(ROOT / "bin/zoria-nox"), "--ask", "what is this"], env=env, timeout=30)
            check(after(n) and "a paper" in last(), "and goes with the next message")
            off("noxInFiles")
            call("nox", "attachFile", str(tmp / "paper.txt"))
            call("nox", "verb", "summarise", str(tmp / "paper.txt"), "false")
            time.sleep(1)
            check(state().get("attachments") == [] and sent() == n + 1, "switched off: the right click's way in is closed, the script's too")

            n = sent()
            check(call("nox", "strata", day) == "true" and after(n) and "wrote the tests" in last() and "Summarise the day" in last(), "STRATA: the day's record and your entry are summarised")
            off("noxInStrata")
            n = sent()
            check(call("nox", "strata", day) == "false" and not after(n, 3), "switched off: the journal is sent nowhere")

            n = sent()
            check(call("nox", "aboutProgram", str(os.getpid()), "python3") == "true" and after(n) and "## process" in last() and "python3" in last(), "SONAR / the scanner: what the system says of a program goes with the question")
            off("noxInSonar")
            n = sent()
            check(call("nox", "aboutProgram", str(os.getpid()), "python3") == "false" and not after(n, 3), "switched off: nothing about a program is sent")

            call("action", "run", "ui:admin")
            time.sleep(4)
            n = sent()
            ok = call("nox", "aboutView") == "true"
            check(ok and after(n) and "SYSADMIN" in last(), "SYSADMIN: ASK NOX sends what the view shows")
            off("noxInSysadmin")
            n = sent()
            check(call("nox", "aboutView") == "false" and not after(n, 3), "switched off: the view stays in SYSADMIN")
    finally:
        server.stop()
    print("nox places: all good" if not fails else f"nox places: {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
