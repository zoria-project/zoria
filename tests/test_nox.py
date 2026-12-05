"""NOX, the local agent's engine (bin/revish-nox, tools/apps/nox*.{cpp,hpp}; PRESETS D40): Hermeticus's loop in C++,
driven here as the shell's panel drives it (one JSON object a line) against a stand-in llama-server
(tests/nox_mock_server.py). What it must keep from Hermeticus: files only inside the workspace, nothing that changes
something without the user's yes, a broken tool call never run; what it adds: the events the panel draws (a network of
tasks, a tree of files, a flow of tokens) and desktop actions run by the shell."""
import json
import os
import queue
import shutil
import subprocess
import sys
import tempfile
import threading
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
from nox_mock_server import MockLlama  # noqa: E402

NOX = ROOT / "bin/revish-nox"


def bwrap_works():
    if not shutil.which("bwrap"):
        return False
    return subprocess.run(["bwrap", "--ro-bind", "/", "/", "--unshare-all", "true"], capture_output=True).returncode == 0


class Nox:
    """bin/revish-nox with a pipe on each side, as services/Nox.qml runs it."""

    def __init__(self, url, workspace, *extra):
        self.p = subprocess.Popen([str(NOX), "--server", url, "--workspace", str(workspace), *extra], stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, bufsize=1)
        self.events = queue.Queue()
        self.seen = []
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self):
        for line in self.p.stdout:
            self.events.put(json.loads(line))

    def cmd(self, **c):
        self.p.stdin.write(json.dumps(c) + "\n")
        self.p.stdin.flush()

    def until(self, pred, timeout=20):
        """Events up to and including the first one `pred` accepts."""
        got = []
        while True:
            ev = self.events.get(timeout=timeout)
            got.append(ev)
            self.seen.append(ev)
            if pred(ev):
                return got

    def close(self):
        if not self.p.stdin.closed:
            self.p.stdin.close()
        if self.p.poll() is None:
            try:
                self.p.wait(10)
            except subprocess.TimeoutExpired:
                self.p.kill()
                self.p.wait(5)
        self.p.stdout.close()


class Engine(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        r = subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "nox"], capture_output=True, text=True)
        if r.returncode != 0 or not NOX.exists():
            raise unittest.SkipTest("bin/revish-nox does not build here: " + r.stderr[-300:])

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.ws = Path(self.tmp.name) / "work"
        self.ws.mkdir()
        (self.ws / "notes.txt").write_text("alpha\nbeta\ngamma\n")
        self.servers, self.procs = [], []

    def tearDown(self):
        for p in self.procs:
            if p.p.poll() is None:
                p.p.kill()
            p.close()
        for s in self.servers:
            s.stop()
        self.tmp.cleanup()

    def start(self, script, *extra):
        server = MockLlama(script).start()
        self.servers.append(server)
        nox = Nox(server.url, self.ws, *extra)
        self.procs.append(nox)
        hello = nox.until(lambda e: e["ev"] == "hello")[-1]
        return server, nox, hello

    def turn(self, nox, text, answer=None, **extra):
        """One request; `answer(ev)` replies to approve / ask / action events. Every event until done."""
        nox.cmd(cmd="send", text=text, **extra)
        evs = []
        while True:
            ev = nox.until(lambda e: e["ev"] in ("approve", "ask", "action", "done"))[-1]
            evs = nox.seen[:]
            if ev["ev"] == "done":
                return evs
            answer(ev)

    def test_hello_says_which_model_and_where(self):
        _, nox, hello = self.start([])
        self.assertEqual((hello["model"], hello["n_ctx"], hello["ok"]), ("mock-model", 8192, True))
        self.assertEqual(hello["workspace"], str(self.ws.resolve()))
        nox.close()

    def test_a_turn_draws_tasks_files_and_tokens(self):
        server, nox, _ = self.start([
            {"reasoning": "let me plan", "tool": "tasks", "args": {"items": "[>] read the notes\n[ ] change beta\n[ ] check it <- 1, 2"}},
            {"tool": "read", "args": {"file": "notes.txt"}},                       # a near-miss name, as small models write
            {"tool": "edit", "args": {"path": "notes.txt", "old": "beta", "new": "BETA\nbeta2"}},
            {"content": "Done: beta is now BETA."},
        ])
        evs = self.turn(nox, "Change beta in my notes", lambda ev: nox.cmd(cmd="approve", id=ev["id"], answer="once"),
                        desktop="# desktop\n- firefox", attach=[{"name": "selection", "text": "beta"}])
        tasks = {e["id"]: e for e in evs if e["ev"] == "task"}
        self.assertEqual(tasks["goal"]["title"], "Change beta in my notes")
        self.assertEqual(tasks["goal"]["state"], "done")
        self.assertEqual(tasks["t3"]["deps"], ["t1", "t2"])                         # the network: what needs what
        self.assertEqual(tasks["t1"]["state"], "doing")
        files = [e for e in evs if e["ev"] == "file"]
        self.assertEqual([(f["path"], f["op"]) for f in files], [("notes.txt", "read"), ("notes.txt", "edit")])
        self.assertEqual((files[1]["added"], files[1]["removed"]), (2, 1))
        tools = [e for e in evs if e["ev"] == "tool" and e["state"] != "running"]
        self.assertTrue(all(t["task"] == "t1" for t in tools if t["name"] in ("read", "edit")))   # calls hang off the task in hand
        self.assertEqual([e["name"] for e in evs if e["ev"] == "approve"], ["edit"])          # reading never asks
        sources = {e["source"] for e in evs if e["ev"] == "context"}
        self.assertTrue({"system", "desktop", "attach:selection", "user", "file:notes.txt", "assistant"} <= sources, sources)
        req = [e for e in evs if e["ev"] == "request"]
        self.assertEqual(len(req), 4)
        self.assertEqual((req[0]["prompt_n"], req[0]["predicted_n"], req[0]["prompt_ms"]), (40, 12, 400.0))
        self.assertIn("reasoning", {e["kind"] for e in evs if e["ev"] == "text"})
        self.assertEqual((self.ws / "notes.txt").read_text(), "alpha\nBETA\nbeta2\ngamma\n")
        first = server.requests[0]["messages"]
        self.assertIn("[desktop.md]", first[1]["content"])
        self.assertIn("[attached: selection]", first[1]["content"])
        self.assertTrue(server.requests[0]["cache_prompt"])
        self.assertNotIn("reasoning_content", json.dumps(server.requests[1]["messages"]))   # the thinking is not kept
        nox.close()

    def test_denied_with_a_reason(self):
        server, nox, _ = self.start([
            {"tool": "write", "args": {"path": "new.txt", "content": "x"}},
            {"content": "OK, I will not."},
        ])
        evs = self.turn(nox, "make a file", lambda ev: nox.cmd(cmd="approve", id=ev["id"], answer="deny", feedback="not now"))
        self.assertIn("denied", [e["state"] for e in evs if e["ev"] == "tool"])
        self.assertFalse((self.ws / "new.txt").exists())
        tool_msg = [m for m in server.requests[1]["messages"] if m["role"] == "tool"][-1]
        self.assertEqual(tool_msg["content"], "user denied this write call and said: not now")
        nox.close()

    def test_always_allows_edits_for_the_rest_of_the_session(self):
        _, nox, _ = self.start([
            {"tool": "write", "args": {"path": "a.txt", "content": "1"}},
            {"tool": "write", "args": {"path": "b.txt", "content": "2"}},
            {"content": "two files"},
        ])
        evs = self.turn(nox, "two files", lambda ev: nox.cmd(cmd="approve", id=ev["id"], answer="always"))
        self.assertEqual(len([e for e in evs if e["ev"] == "approve"]), 1)
        self.assertEqual(((self.ws / "a.txt").read_text(), (self.ws / "b.txt").read_text()), ("1", "2"))
        nox.close()

    def test_nothing_outside_the_workspace(self):
        (Path(self.tmp.name) / "secret.txt").write_text("no")
        server, nox, _ = self.start([
            {"tool": "read", "args": {"path": "../secret.txt"}},
            {"tool": "write", "args": {"path": "/tmp/nox-escape.txt", "content": "x"}},
            {"tool": "edit", "args": {"path": ".git/config", "old": "a", "new": "b"}},
            {"content": "cannot"},
        ])
        (self.ws / ".git").mkdir()
        (self.ws / ".git/config").write_text("a")
        self.turn(nox, "escape", lambda ev: nox.cmd(cmd="approve", id=ev["id"], answer="once"))
        results = [m["content"] for m in server.requests[-1]["messages"] if m["role"] == "tool"]
        self.assertTrue(results[0].startswith("error: access denied"), results[0])
        self.assertTrue(results[1].startswith("error: access denied"), results[1])
        self.assertIn("protected", results[2])
        self.assertFalse(Path("/tmp/nox-escape.txt").exists())
        self.assertEqual((self.ws / ".git/config").read_text(), "a")
        nox.close()

    def test_a_desktop_action_is_asked_for_then_run_by_the_shell(self):
        server, nox, _ = self.start([
            {"tool": "desktop", "args": {"action": "workspace:2"}},
            {"content": "on workspace 2"},
        ])
        order = []

        def answer(ev):
            order.append(ev["ev"])
            if ev["ev"] == "approve":
                nox.cmd(cmd="approve", id=ev["id"], answer="once")
            elif ev["ev"] == "action":
                self.assertEqual(ev["action"], "workspace:2")
                nox.cmd(cmd="result", id=ev["id"], ok=True, text="switched to workspace 2")
        self.turn(nox, "go to workspace 2", answer)
        self.assertEqual(order, ["approve", "action"])
        self.assertEqual([m for m in server.requests[1]["messages"] if m["role"] == "tool"][-1]["content"], "switched to workspace 2")
        nox.close()

    def test_ask_waits_for_the_user(self):
        server, nox, _ = self.start([
            {"tool": "ask", "args": {"question": "Which one?", "options": "red, blue"}},
            {"content": "blue it is"},
        ])

        def answer(ev):
            self.assertEqual((ev["question"], ev["options"]), ("Which one?", ["red", "blue"]))
            nox.cmd(cmd="answer", id=ev["id"], text="blue")
        self.turn(nox, "pick", answer)
        self.assertEqual([m for m in server.requests[1]["messages"] if m["role"] == "tool"][-1]["content"], "user answered: blue")
        nox.close()

    def test_a_broken_call_is_never_run(self):
        server, nox, _ = self.start([
            {"tool": "write", "args": '{"path": "x.txt", "content": "unfinished'},
            {"content": "sorry"},
        ])
        evs = self.turn(nox, "write", lambda ev: self.fail("a broken call must not ask"))
        self.assertFalse((self.ws / "x.txt").exists())
        self.assertFalse([e for e in evs if e["ev"] == "tool"])
        sent = server.requests[1]["messages"]
        self.assertEqual(sent[-2]["tool_calls"][0]["function"]["arguments"], "{}")      # valid JSON stays in the history
        self.assertIn("not valid JSON", sent[-1]["content"])
        nox.close()

    def test_stop_ends_the_turn(self):
        server, nox, _ = self.start([{"content": "x" * 400, "delay": 0.05}, {"content": "next"}])
        nox.cmd(cmd="send", text="talk")
        nox.until(lambda e: e["ev"] == "text")
        nox.cmd(cmd="stop")
        evs = nox.until(lambda e: e["ev"] == "done", timeout=10)
        self.assertIn({"ev": "info", "text": "stopped"}, evs)
        self.assertEqual([e for e in evs if e["ev"] == "task"][-1]["state"], "dropped")
        nox.close()

    def test_a_server_that_is_not_there(self):
        nox = Nox("http://127.0.0.1:9", self.ws)
        self.procs.append(nox)
        evs = nox.until(lambda e: e["ev"] == "error")
        self.assertFalse(evs[0]["ok"])
        nox.cmd(cmd="send", text="hello")
        evs = nox.until(lambda e: e["ev"] == "done")
        self.assertTrue([e for e in evs if e["ev"] == "error"])
        nox.close()

    @unittest.skipUnless(bwrap_works(), "bwrap cannot make a sandbox here")
    def test_bash_runs_in_the_sandbox(self):
        server, nox, _ = self.start([
            {"tool": "bash", "args": {"cmd": "ls"}},                                   # safe: no approval
            {"tool": "bash", "args": {"cmd": "echo hi > made.txt; ls ~; cat /etc/hostname >/dev/null; echo $HOME"}},
            {"content": "done"},
        ])
        evs = self.turn(nox, "look", lambda ev: nox.cmd(cmd="approve", id=ev["id"], answer="once"))
        self.assertEqual(len([e for e in evs if e["ev"] == "approve"]), 1)         # only the one that writes
        results = [m["content"] for m in server.requests[-1]["messages"] if m["role"] == "tool"]
        self.assertIn("notes.txt", results[0])
        self.assertTrue((self.ws / "made.txt").exists())
        home_listing = results[1].split("\n")
        self.assertNotIn(".config", home_listing)                                   # the real home is not visible
        nox.close()


if __name__ == "__main__":
    unittest.main()
