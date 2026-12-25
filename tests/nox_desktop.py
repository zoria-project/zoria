"""NOX, a program of its own, on ZORIA's desktop in a private session: it takes over what the shell's settings said of it at
its first start, looks as the preset does, stays when the shell reloads, and in desktop mode asks before it acts: a click on
ONCE (a real pointer) closes the window it named, on DENY nothing happens. The model is a stand-in that asks for the action.

    python3 tests/nox_desktop.py
"""
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import privatewl as wl  # noqa: E402
from nox_mock_server import MockLlama  # noqa: E402
from shots import ROOT  # noqa: E402
from wsession import session  # noqa: E402

SHOTS = ROOT / ".work/shots"
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def main():
    subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "nox"], check=True)
    SHOTS.mkdir(parents=True, exist_ok=True)
    tmp = Path(tempfile.mkdtemp(prefix="zoria-nox-desktop-"))
    act = lambda what: {"tool": "desktop", "args": {"action": what}}
    server = MockLlama([{"content": "a word"}, act("window:close:1"), {"content": "left alone"}, act("window:close:1"), {"content": "closed"}, act("cmd:rm -rf /"), {"content": "refused"}]).start()
    extra = {"config.noxServer": server.url, "config.noxWorkspace": str(tmp), "config.noxWrite": "never", "config.noxUnloadAfter": 7}
    try:
        with session("GHOST", extra=extra, env_extra={"ZORIA_NOX_ONLY_SERVER": "1"}, plugins_extra=("stipc",)) as env:
            def call(*a):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

            def nox(*a, **kw):
                return subprocess.run([str(ROOT / "bin/zoria-nox"), *a], env=env, capture_output=True, text=True, timeout=30, **kw).stdout

            def state():
                return json.loads(nox("--state") or "{}")

            def wait(cond, seconds=20):
                t0 = time.time()
                while time.time() - t0 < seconds:
                    s = state()
                    if s and cond(s):
                        return s
                    time.sleep(0.25)
                return state()

            def said(s):
                return [m["text"] for m in s.get("messages", []) if m["role"] == "assistant"]

            check(call("nox", "ask", "hello, one, two") == "true", "the launcher's question is handed over")
            s = wait(lambda s: said(s) and not s["busy"])
            check(said(s) == ["a word"] and s["messages"][0]["text"] == "hello, one, two" and s["open"], f"NOX opens and answers ({s.get('messages')})")
            ini = (Path(env["XDG_CONFIG_HOME"]) / "nox/nox.ini").read_text()
            check(f"server={server.url}" in ini.replace('"', "") and "write=never" in ini and "unloadAfter=7" in ini, "what the shell's settings said of it is taken over at its first start")
            t0 = time.time()
            while time.time() - t0 < 5 and not json.loads(call("nox", "state")).get("connected"):
                time.sleep(0.2)
            now = json.loads(call("nox", "state"))
            check(now["connected"] and not now["busy"] and now["workspace"] == str(tmp), f"the shell sees what it is doing ({now})")
            time.sleep(1)
            subprocess.run(["grim", str(SHOTS / "nox-window.png")], env=env, check=True)

            call("nox", "mode", "desktop")
            s = wait(lambda s: s["mode"] == "desktop")
            check(s["mode"] == "desktop" and s["messages"] == [], "DESKTOP: another job, a new conversation")
            subprocess.Popen(["foot", "-a", "victim", "-T", "victim"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            t0 = time.time()
            while time.time() - t0 < 10 and "victim" not in call("nox", "desktop"):
                time.sleep(0.3)
            time.sleep(1)

            def views():
                return {v["app-id"]: v for v in wl.wayfire_call(env, "window-rules/list-views") if v.get("app-id") in ("zoria-nox", "victim")}

            def click_answer(name):
                """the answer's button, found by its words' place in the window the program itself reports"""
                wl.wayfire_call(env, "window-rules/focus-view", {"id": views()["zoria-nox"]["id"]})
                time.sleep(0.6)
                box = json.loads(nox("--state"))["buttons"][name]
                g = views()["zoria-nox"]["geometry"]
                b = views()["zoria-nox"].get("base-geometry", g)
                wl.wayfire_call(env, "stipc/move_cursor", {"x": b["x"] + (b["width"] - box["window"][0]) // 2 + box["x"], "y": b["y"] + (b["height"] - box["window"][1]) + box["y"]})
                time.sleep(0.2)
                wl.wayfire_call(env, "stipc/feed_button", {"combo": "BTN_LEFT", "mode": "full"})

            # the window it is asked about is the newest: number 1 of the page made for that message, unless NOX is in front
            def number():
                line = next((ln for ln in call("nox", "desktop").splitlines() if "victim" in ln and ln[:1].isdigit()), "0.")
                return int(line.split(".")[0])

            def aim():
                for reply in server.script:
                    if str(reply.get("args", {}).get("action")).startswith("window:close"):
                        reply["args"] = {"action": f"window:close:{number()}"}

            aim()
            nox("--ask", "close", "that", "window")
            s = wait(lambda s: s["approvals"] and s["approvals"][0]["text"] != s["approvals"][0]["args"]["action"])       # the shell's words come a moment after the card
            check(s["approvals"] and "close window" in s["approvals"][0]["text"] and "victim" in s["approvals"][0]["text"], f"it asks, in the desktop's own words ({s['approvals']})")
            time.sleep(0.5)
            subprocess.run(["grim", str(SHOTS / "nox-asks.png")], env=env, check=True)
            click_answer("DENY")
            s = wait(lambda s: not s["busy"] and said(s))
            check(not s["approvals"] and "victim" in views(), "DENY: the window is still there")
            aim()                                                 # NOX is in front now: the list has another order
            nox("--ask", "close", "it", "after", "all")
            wait(lambda s: s["approvals"])
            click_answer("ONCE")
            s = wait(lambda s: not s["busy"] and "closed" in said(s))
            check("victim" not in views() and "closed" in said(s), "ONCE: it is closed")
            last = str(server.requests[-1]["messages"][-1]["content"])
            check("done: window:close" in last and "[desktop.md]" in last and "victim" not in last, "and NOX read the desktop as it is after that")
            journal = (Path(env["XDG_STATE_HOME"]) / "zoria/nox/journal.md").read_text()
            check("refused · do on the desktop" in journal and "did on the desktop · close window" in journal and "(victim" in journal.split("did on the desktop")[1], "both answers are in the journal")
            nox("--ask", "now", "something", "else")
            s = wait(lambda s: s["approvals"] or (not s["busy"] and "refused" in said(s)))
            if s["approvals"]:
                click_answer("ONCE")
                s = wait(lambda s: not s["busy"] and "refused" in said(s))
            check("not an action this desktop offers" in str(server.requests[-1]["messages"][-1]["content"]), "a command is not an action, even with your yes")

            pid = subprocess.run(["pgrep", "-x", "zoria-nox"], capture_output=True, text=True, env=env).stdout
            call("action", "run", "ui:reload")
            time.sleep(4)
            check("refused" in said(state()) and pid, "the shell reloads, the conversation stays")
    finally:
        server.stop()
    print("nox desktop: all good" if not fails else f"nox desktop: {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
