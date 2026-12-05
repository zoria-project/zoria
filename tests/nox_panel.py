#!/usr/bin/env python3
"""NOX's panel (PRESETS D40; services/Nox.qml, modules/panels/NoxPanel.qml) in a private labwc session (tests/lsession.py),
with the real engine (bin/revish-nox) and a stand-in for llama-server (tests/nox_mock_server.py) — never the user's model.
The selection goes along as a chip; a turn draws the tasks as a network (one waits for two others), the files as a tree
(notes.txt read, then changed) and the flow of tokens; the edit waits in the bar until it is allowed; a desktop action
runs only after its click and only from desktop.md's list, a shell command never. Shots go to .work/shots.

    python3 tests/nox_panel.py
"""
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import session  # noqa: E402
from nox_mock_server import MockLlama  # noqa: E402
from shots import ROOT  # noqa: E402

SHOTS = ROOT / ".work/shots"


def main():
    fails = []

    def check(ok, what):
        print(("ok    " if ok else "FAIL  ") + what)
        if not ok:
            fails.append(what)

    if not (ROOT / "bin/revish-nox").exists():
        subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--only", "nox"], check=True)
    SHOTS.mkdir(parents=True, exist_ok=True)
    ws = Path(tempfile.mkdtemp(prefix="revish-nox-ws-"))
    (ws / "notes.txt").write_text("alpha\nbeta\ngamma\n")
    server = MockLlama([
        {"reasoning": "first a plan", "tool": "tasks", "args": {"items": "[>] read the notes\n[ ] change beta\n[ ] check it <- 1, 2"}},
        {"tool": "read", "args": {"path": "notes.txt"}},
        {"tool": "edit", "args": {"path": "notes.txt", "old": "beta", "new": "BETA\nbeta2"}},
        {"tool": "tasks", "args": {"items": "[x] read the notes\n[x] change beta\n[>] check it <- 1, 2"}},
        {"content": "Done: beta is now BETA."},
        {"tool": "desktop", "args": {"action": "workspace:2"}},
        {"content": "You are on workspace 2."},
    ]).start()
    try:
        with session("VESPER", extra={"config.noxServer": server.url, "config.noxWorkspace": str(ws)}) as env:
            def call(*a):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

            def state():
                try:
                    return json.loads(call("nox", "state") or "{}")
                except ValueError:
                    return {}

            def wait(cond, seconds=60):
                t0 = time.time()
                while time.time() - t0 < seconds:
                    s = state()
                    if cond(s):
                        return s
                    time.sleep(0.5)
                return state()

            def shot(name):
                subprocess.run(["grim", str(SHOTS / f"nox-{name}.png")], env=env)

            time.sleep(4)
            # Nox is a singleton made on first use (this call), and it looks for the engine in the background
            check(wait(lambda s: s.get("engine") is True, 10).get("engine") is True, "the engine is there (bin/revish-nox)")
            call("nox", "attachText", "selection", "beta")
            s = wait(lambda s: s.get("open"), 10)
            check(s.get("open") and s.get("attachments") == ["selection"], f"the selection waits as a chip, the panel opens ({s.get('attachments')})")

            call("nox", "send", "Change beta in my notes")
            s = wait(lambda s: s.get("approvals"))
            check([a["name"] for a in s.get("approvals", [])] == ["edit"], f"the edit waits for a click ({[a['name'] for a in s.get('approvals', [])]})")
            check((ws / "notes.txt").read_text() == "alpha\nbeta\ngamma\n", "nothing is changed before it")
            time.sleep(1)
            shot("approve")
            call("nox", "approve", s["approvals"][0]["id"], "once")
            s = wait(lambda s: not s.get("busy") and any(m["role"] == "assistant" and "BETA" in m["text"] for m in s.get("messages", [])))
            check((ws / "notes.txt").read_text() == "alpha\nBETA\nbeta2\ngamma\n", "after it, the file is changed")
            tasks = {t["id"]: t for t in s.get("tasks", [])}
            check(tasks.get("t3", {}).get("deps") == ["t1", "t2"], f"the network: the check waits for the other two ({tasks.get('t3')})")
            check(tasks.get("goal", {}).get("state") == "done", "and the request is done")
            files = {f["path"]: f for f in s.get("files", [])}
            f = files.get("notes.txt", {})
            check(f.get("ops", {}).get("read") and f.get("ops", {}).get("edit") and (f.get("added"), f.get("removed")) == (2, 1),
                  f"the tree: notes.txt read, then changed +2 −1 ({f})")
            sources = {c["source"] for c in s.get("context", [])}
            check({"desktop", "user", "attach:selection"} <= sources, f"the flow: the desktop, your words and the selection feed it ({sorted(sources)})")
            check(s.get("requests") == 5, f"five requests to the model ({s.get('requests')})")
            time.sleep(1)
            shot("done")

            before = json.loads(call("action", "inspect") or "{}").get("workspace")
            call("nox", "send", "Go to workspace 2")
            s = wait(lambda s: s.get("approvals"))
            check(s.get("approvals") and s["approvals"][0]["name"] == "desktop", "a desktop action waits for a click too")
            check(json.loads(call("action", "inspect") or "{}").get("workspace") == before, "and nothing happens before it")
            call("nox", "approve", s["approvals"][0]["id"], "once")
            s = wait(lambda s: not s.get("busy") and any("workspace 2" in m["text"] for m in s.get("messages", []) if m["role"] == "assistant"))
            time.sleep(1.5)
            check(json.loads(call("action", "inspect") or "{}").get("workspace") == 2, "after it, workspace 2 is in front")

            n = len(state().get("messages", []))
            check(call("nox", "inject", json.dumps({"ev": "action", "id": "x1", "action": "cmd:touch " + str(ws / "pwned")})) == "true",
                  "an action event for a shell command is taken in")
            time.sleep(1)
            check(not (ws / "pwned").exists() and not any(m["text"].startswith("desktop:") for m in state().get("messages", [])[n:]),
                  "but never run")
            time.sleep(1)
            journal = Path(call("nox", "journal"))
            kept = journal.read_text() if journal.exists() else ""
            check("allowed once · edit notes.txt" in kept and "did on the desktop · " in kept and "cmd:" not in kept,
                  f"the journal keeps what you let it do, and nothing else ({kept.count(chr(10))} lines)")
            call("nox", "verb", "summarise", str(ws / "notes.txt"), "false")
            s = wait(lambda s: any(m["role"] == "user" and m["text"].startswith("Summarise notes.txt") for m in s.get("messages", [])), 20)
            check(any(m["role"] == "user" and m["text"].startswith("Summarise notes.txt") and m.get("attached") == ["notes.txt"]
                      for m in s.get("messages", [])), "a quick verb from a right click asks at once, with the file")
            wait(lambda s: not s.get("busy"), 20)
            md = call("nox", "desktop")
            check("```revish" in md and "workspace:2" in md and "cmd:" not in md and "ui:session" not in md, "desktop.md lists actions, never a command or the session")
    finally:
        server.stop()
    print("nox panel: " + ("all good" if not fails else f"{len(fails)} failed"))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
