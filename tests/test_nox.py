"""NOX, the local agent's engine (bin/zoria-nox, tools/apps/nox*.{cpp,hpp}; PRESETS D40): Hermeticus's loop in C++,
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
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
from nox_mock_server import MockLlama  # noqa: E402

NOX = ROOT / "bin/zoria-nox"


def bwrap_works():
    if not shutil.which("bwrap"):
        return False
    return subprocess.run(["bwrap", "--ro-bind", "/", "/", "--unshare-all", "true"], capture_output=True).returncode == 0


class Nox:
    """bin/zoria-nox with a pipe on each side, as services/Nox.qml runs it."""

    def __init__(self, url, workspace, *extra, env=None):
        self.p = subprocess.Popen([str(NOX), "--server", url, "--workspace", str(workspace), *extra], stdin=subprocess.PIPE,
                                  stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, bufsize=1, env=env)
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
            raise unittest.SkipTest("bin/zoria-nox does not build here: " + r.stderr[-300:])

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

    def start(self, script, *extra, env=None):
        server = MockLlama(script).start()
        self.servers.append(server)
        nox = Nox(server.url, self.ws, *extra, env=env)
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

    # ---- ROADMAP 25: what it may do is the user's
    def test_a_path_outside_asks_and_always_grants_the_folder(self):
        out = Path(self.tmp.name) / "elsewhere"
        out.mkdir()
        (out / "a.txt").write_text("first")
        (out / "b.txt").write_text("second")
        server, nox, hello = self.start([
            {"tool": "read", "args": {"path": str(out / "a.txt")}},
            {"tool": "read", "args": {"path": str(out / "a.txt")}},
            {"tool": "read", "args": {"path": str(out / "b.txt")}},
            {"tool": "read", "args": {"path": str(out / "b.txt")}},
            {"tool": "write", "args": {"path": str(out / "c.txt"), "content": "x"}},
            {"content": "done"},
        ])
        self.assertEqual((hello["outside"], hello["write"], hello["exec"], hello["mode"], hello["grants"]), ("ask", "ask", "ask", "general", []))
        answers = iter(["deny", "once", "always", "deny"])
        asked = []

        def answer(ev):
            asked.append((ev["name"], ev["args"].get("write"), ev["args"].get("folder")))
            nox.cmd(cmd="approve", id=ev["id"], answer=next(answers))
        self.turn(nox, "look elsewhere", answer)
        results = [m["content"] for m in server.requests[-1]["messages"] if m["role"] == "tool"]
        self.assertIn("did not let you read", results[0])                   # denied
        self.assertIn("first", results[1])                                  # once: this call only
        self.assertIn("second", results[2])                                 # asked again; always: the folder is granted
        self.assertIn("second", results[3])                                 # ... so this one did not ask
        self.assertIn("did not let you change", results[4])                 # granted to read, not to write: asked, denied
        self.assertEqual(asked, [("outside", False, str(out))] * 3 + [("outside", True, str(out))])
        self.assertFalse((out / "c.txt").exists())
        grants = [e for e in nox.seen if e["ev"] == "hello"][-1]["grants"]
        self.assertEqual(grants, [{"path": str(out), "write": False}])
        nox.close()

    def test_settings_that_never_allow_take_the_tool_away(self):
        server, nox, hello = self.start([
            {"tool": "write", "args": {"path": "new.txt", "content": "x"}},
            {"tool": "bash", "args": {"cmd": "touch made.txt"}},
            {"content": "cannot"},
        ], "--write", "never", "--exec", "never")
        self.assertEqual((hello["write"], hello["exec"]), ("never", "never"))
        self.turn(nox, "change things", lambda ev: nox.cmd(cmd="approve", id=ev["id"], answer="once"))
        offered = [f["function"]["name"] for f in server.requests[0]["tools"]]
        self.assertTrue({"read", "ls", "grep", "desktop"} <= set(offered) and not {"write", "edit", "bash"} & set(offered), offered)
        results = [m["content"] for m in server.requests[-1]["messages"] if m["role"] == "tool"]
        self.assertIn("do not let you change files", results[0])            # a small model may call it anyway
        self.assertIn("do not let you run commands", results[1])
        self.assertFalse([e for e in nox.seen if e["ev"] == "approve"])
        self.assertFalse((self.ws / "new.txt").exists() or (self.ws / "made.txt").exists())
        nox.close()

    def test_allow_does_not_ask_and_a_change_of_policy_holds_at_once(self):
        server, nox, _ = self.start([
            {"tool": "write", "args": {"path": "one.txt", "content": "1"}},
            {"content": "written"},
            {"tool": "write", "args": {"path": "two.txt", "content": "2"}},
            {"content": "asked"},
        ], "--write", "allow")
        self.turn(nox, "write one", lambda ev: self.fail("allow must not ask: " + str(ev)))
        self.assertEqual((self.ws / "one.txt").read_text(), "1")
        nox.cmd(cmd="policy", write="ask")
        self.assertEqual(nox.until(lambda e: e["ev"] == "hello")[-1]["write"], "ask")
        asked = []
        self.turn(nox, "write two", lambda ev: (asked.append(ev["name"]), nox.cmd(cmd="approve", id=ev["id"], answer="deny")))
        self.assertEqual(asked, ["write"])
        self.assertFalse((self.ws / "two.txt").exists())
        nox.close()

    def test_modes_have_their_own_instructions(self):
        server, nox, hello = self.start([{"content": "hi"}, {"content": "hi"}], "--mode", "desktop")
        self.assertEqual(hello["mode"], "desktop")
        self.turn(nox, "hello")
        self.assertIn("agent of the user's desktop", server.requests[-1]["messages"][0]["content"])
        nox.cmd(cmd="mode", name="code")
        self.assertEqual(nox.until(lambda e: e["ev"] == "hello")[-1]["mode"], "code")
        self.turn(nox, "hello")
        system = server.requests[-1]["messages"][0]["content"]
        self.assertIn("coding agent", system)
        self.assertIn(str(self.ws), system)
        self.assertEqual(len(server.requests[-1]["messages"]), 2)            # a new conversation: another job
        nox.close()

    def test_models_lists_what_answers_and_what_is_on_disk(self):
        server = MockLlama([]).start()
        self.servers.append(server)
        models = Path(self.tmp.name) / "models"
        (models / "deep").mkdir(parents=True)
        for name in ("small-q4.gguf", "deep/big-00001-of-00002.gguf", "deep/big-00002-of-00002.gguf", "mmproj-small.gguf", "notes.txt"):
            (models / name).write_text("x")
        env = dict(os.environ, ZORIA_NOX_MODEL_DIRS=str(models), ZORIA_NOX_ONLY_SERVER="1")       # never the user's own ports
        r = subprocess.run([str(NOX), "--models", "--server", server.url], capture_output=True, text=True, env=env, timeout=30)
        found = json.loads(r.stdout)
        self.assertEqual(found["servers"], [{"url": server.url, "model": "mock-model", "n_ctx": 8192}])
        self.assertEqual(sorted(f["name"] for f in found["files"]), ["big-00001-of-00002", "small-q4"])     # no projector, no later part
        self.assertIn("llama_server", found)

    # ---- ROADMAP 198: the models leave memory after use
    def unload(self, url):
        r = subprocess.run([str(NOX), "--unload", "--server", url], capture_output=True, text=True, timeout=30)
        return json.loads(r.stdout)

    def test_unload_asks_a_router_to_let_its_loaded_models_go(self):
        server = MockLlama([], router={"text-model": "loaded", "vision-model": "loaded", "spare": "unloaded"}).start()
        self.servers.append(server)
        self.assertEqual(sorted(self.unload(server.url)["unloaded"]), ["text-model", "vision-model"])
        self.assertEqual(sorted(server.unloads), ["text-model", "vision-model"])          # the one already out is left alone
        self.assertEqual(set(server.router.values()), {"unloaded"})

    def test_unload_tells_ollama_to_keep_nothing(self):
        server = MockLlama([], ollama=["qwen:7b", "llava:7b"]).start()
        self.servers.append(server)
        self.assertEqual(self.unload(server.url)["unloaded"], ["qwen:7b", "llava:7b"])
        self.assertEqual(server.ollama, [])

    def test_unload_on_a_plain_server_does_nothing_and_says_so(self):
        server = MockLlama([]).start()
        self.servers.append(server)
        self.assertEqual(self.unload(server.url)["unloaded"], [])
        self.assertEqual(server.requests, [])                                              # no completion asked for

    def test_unload_never_reaches_a_server_elsewhere(self):
        self.assertEqual(self.unload("http://8.8.8.8:8080"), {"server": "http://8.8.8.8:8080", "refused": "8.8.8.8"})

    # ---- PRESETS D45: local models only; anything else is a deliberate override
    def test_where_an_address_is(self):
        def where(url):
            return subprocess.run([str(NOX), "--where", url], capture_output=True, text=True, timeout=20).stdout.strip()
        for url in ("http://127.0.0.1:8080", "http://localhost:8080", "http://[::1]:8080", "http://192.168.1.20:8080", "http://10.0.0.5", "http://172.16.4.4",
                    "http://nas.local:8080", "http://box.lan", "http://[fd00::1]:80"):
            self.assertEqual(where(url), "local", url)
        for url, host in (("https://api.openai.com/v1", "api.openai.com"), ("http://8.8.8.8", "8.8.8.8"), ("http://172.32.0.1", "172.32.0.1"),
                          ("http://some-host:8080", "some-host"), ("http://localhost.evil.com", "localhost.evil.com")):
            self.assertEqual(where(url), host, url)

    def test_a_server_that_is_not_local_gets_nothing(self):
        env = dict(os.environ, ZORIA_TEST="1", ZORIA_NOX_TEST_AWAY="provider.example")      # the stand-in counts as elsewhere
        server, nox, hello = self.start([{"content": "should never be said"}], env=env)
        self.assertEqual((hello["ok"], hello["blocked"], hello["external"], hello["to"]), (False, True, False, "provider.example"))
        evs = self.turn(nox, "hello")
        self.assertTrue(any(e["ev"] == "error" and "local models only" in e["text"] for e in evs))
        self.assertEqual((server.requests, server.gets), ([], []))                              # not one byte went there
        nox.close()

    def test_after_the_override_every_request_says_where_it_goes_and_the_key_is_the_keyrings(self):
        fake = Path(self.tmp.name) / "bin"
        fake.mkdir()
        (fake / "secret-tool").write_text('#!/bin/sh\n[ "$*" = "lookup service zoria-nox host provider.example" ] && printf "test-key-123\\n"\n')
        (fake / "secret-tool").chmod(0o755)
        env = dict(os.environ, ZORIA_TEST="1", ZORIA_NOX_TEST_AWAY="provider.example", PATH=str(fake) + ":" + os.environ["PATH"])
        server, nox, hello = self.start([{"content": "from afar"}], "--external", env=env)
        self.assertEqual((hello["ok"], hello["blocked"], hello["external"], hello["to"]), (True, False, True, "provider.example"))
        evs = self.turn(nox, "hello")
        self.assertTrue(any(e["ev"] == "info" and "leaves your computer for provider.example" in e["text"] for e in evs))
        self.assertEqual(server.auth, ["Bearer test-key-123"])
        self.assertNotIn("cache_prompt", server.requests[0])                # llama.cpp's own fields stay home
        self.assertNotIn("test-key-123", json.dumps(nox.seen))              # the key is in no event
        nox.close()

    def test_a_local_server_needs_no_override_and_gets_no_key(self):
        server, nox, hello = self.start([{"content": "hi"}])
        self.assertEqual((hello["to"], hello["blocked"], hello["external"]), ("local", False, False))
        evs = self.turn(nox, "hello")
        self.assertEqual(server.auth, [""])
        self.assertFalse(any(e["ev"] == "info" and "leaves your computer" in e["text"] for e in evs))
        nox.close()

    def test_nothing_outside_the_workspace(self):
        (Path(self.tmp.name) / "secret.txt").write_text("no")
        server, nox, _ = self.start([
            {"tool": "read", "args": {"path": "../secret.txt"}},
            {"tool": "write", "args": {"path": "/tmp/nox-escape.txt", "content": "x"}},
            {"tool": "edit", "args": {"path": ".git/config", "old": "a", "new": "b"}},
            {"content": "cannot"},
        ], "--outside", "never")
        (self.ws / ".git").mkdir()
        (self.ws / ".git/config").write_text("a")
        self.turn(nox, "escape", lambda ev: nox.cmd(cmd="approve", id=ev["id"], answer="once"))
        results = [m["content"] for m in server.requests[-1]["messages"] if m["role"] == "tool"]
        self.assertIn("outside the workspace", results[0])           # kept inside by the settings: not even asked
        self.assertIn("outside the workspace", results[1])
        self.assertFalse([e for e in nox.seen if e["ev"] == "approve" and e["name"] == "outside"])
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

    def errors(self, evs):
        return [e["text"] for e in evs if e["ev"] == "error"]

    def test_no_answer_is_asked_for_once_more_then_said(self):
        server, nox, _ = self.start([{"content": ""}, {"content": "here"}, {"content": ""}, {"content": " \n"}, {"content": "back"},
                                     {"reasoning": "hm"}, {"reasoning": "hm"}])
        evs = self.turn(nox, "one")
        self.assertEqual(self.errors(evs), [])
        self.assertIn("empty", server.requests[1]["messages"][-1]["content"])           # nudged
        nox.seen.clear()
        self.assertIn("gave no answer, twice", self.errors(self.turn(nox, "two"))[0])
        nox.seen.clear()
        self.assertEqual(self.errors(self.turn(nox, "three")), [])                       # and the conversation goes on
        last = server.requests[4]["messages"]
        self.assertEqual([(m["role"], m["content"]) for m in last[1:]],            # no empty message, no nudge left behind,
                         [("user", "one"), ("assistant", "here"), ("user", "three")])        # and never two of the user's in a row
        for r in server.requests:
            roles = [m["role"] for m in r["messages"]]
            self.assertNotIn(("user", "user"), list(zip(roles, roles[1:])))
        nox.seen.clear()
        self.assertIn("thought about it twice", self.errors(self.turn(nox, "four"))[0])
        nox.close()

    def said_to(self, server, n):
        return [(m["role"], m["content"]) for m in server.requests[n]["messages"][1:]]

    def test_a_question_without_an_answer_leaves_the_conversation(self):
        server, nox, _ = self.start([{"content": "hi"}, {"status": 400, "message": "roles must alternate"}, {"drop": True}, {"content": "fine"},
                                     {"tool": "read", "args": {"path": "notes.txt"}}, {"drop": True}, {"content": "now"}])
        self.turn(nox, "one")
        for text, why in (("refused", "roles must alternate"), ("dropped", "without an answer")):
            nox.seen.clear()
            evs = self.turn(nox, text)
            self.assertIn(why, self.errors(evs)[0])
            self.assertTrue([e for e in evs if e["ev"] == "info" and "send it again" in e["text"]])
        nox.seen.clear()
        evs = self.turn(nox, "two")
        self.assertFalse([e for e in evs if e["ev"] == "info" and "send it again" in e["text"]])
        self.assertEqual(self.said_to(server, 3), [("user", "one"), ("assistant", "hi"), ("user", "two")])
        nox.seen.clear()
        evs = self.turn(nox, "look")                                                     # a tool ran before it broke off: that stays
        self.assertFalse([e for e in evs if e["ev"] == "info" and "send it again" in e["text"]])
        self.turn(nox, "go on")
        self.assertEqual([r for r, _ in self.said_to(server, 6)][-4:], ["user", "assistant", "tool", "user"])
        nox.close()

    def test_what_was_stopped_is_not_done_with_the_next_question(self):
        server, nox, _ = self.start([{"hang": 3}, {"content": "hello"}])
        nox.cmd(cmd="send", text="remove everything")
        for _ in range(100):
            if server.requests:
                break
            time.sleep(0.05)
        nox.cmd(cmd="stop")
        evs = nox.until(lambda e: e["ev"] == "done")
        self.assertTrue([e for e in evs if e["ev"] == "info" and "will not remember" in e["text"]])
        nox.seen.clear()
        self.turn(nox, "hi")
        self.assertEqual(self.said_to(server, 1), [("user", "hi")])
        nox.close()

    def test_a_refusal_is_an_answer(self):
        _, nox, _ = self.start([{"refusal": "I can't help with that."}])
        evs = self.turn(nox, "hm")
        self.assertEqual(self.errors(evs), [])
        self.assertIn("I can't help with that.", "".join(e["delta"] for e in evs if e["ev"] == "text"))
        nox.close()

    def test_an_answer_that_breaks_off_is_no_whole_answer(self):
        server, nox, _ = self.start([{"content": "The gate is", "drop": True}, {"content": " open"},
                                     {"tool": "write", "args": {"path": "x.txt", "content": "part"}, "drop": True}, {"drop": True}])
        self.assertIn("broke off in the middle", self.errors(self.turn(nox, "tell"))[0])
        nox.seen.clear()
        self.assertEqual(self.errors(self.turn(nox, "continue")), [])
        self.assertIn("The gate is [cut off]", [m["content"] for m in server.requests[1]["messages"]])
        nox.seen.clear()
        self.assertIn("broke off", self.errors(self.turn(nox, "write", lambda ev: self.fail("a call in a broken-off answer must not ask")))[0])
        self.assertFalse((self.ws / "x.txt").exists())
        nox.seen.clear()
        self.assertIn("without an answer", self.errors(self.turn(nox, "again"))[0])
        nox.close()

    def test_a_silent_server_is_not_waited_for_without_end(self):
        env = {**os.environ, "ZORIA_NOX_SILENT_MS": "900,500"}
        _, nox, _ = self.start([{"content": "Half", "hang": 4}, {"hang": 4}, {"content": "slow but steady", "delay": 0.25}], env=env)
        began = time.time()
        self.assertIn("went silent in the middle", self.errors(self.turn(nox, "one"))[0])
        nox.seen.clear()
        self.assertIn("no sign of an answer", self.errors(self.turn(nox, "two"))[0])
        self.assertLess(time.time() - began, 3.5)
        nox.seen.clear()
        self.assertEqual(self.errors(self.turn(nox, "three")), [])                       # each word restarts the clock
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

    def _make_fake_zoriafs(self):
        mnt = Path(self.tmp.name) / "zoria_mnt"
        for sub in ("win/2", "tasks", "pins", "panels/net", "clip", "locket", "nox"):
            (mnt / sub).mkdir(parents=True)
        (mnt / "README").write_text("ZORIAFS\n")
        (mnt / "workspace").write_text("2\n")
        (mnt / "preset").write_text("STANDARD\n")
        (mnt / "win/index").write_text("2\tweles\t2\tfocused\t123\t0.1\tWeles\n")
        (mnt / "win/2/app").write_text("weles\n")
        os.symlink("2", mnt / "win/current")
        (mnt / "panels/net/ctl").write_text("")
        (mnt / "tasks/index").write_text("buy-milk.m1\ttask\t-\t-\tBuy milk\n")
        (mnt / "tasks/buy-milk.m1").write_text("Buy milk\n")
        (mnt / "tasks/new").write_text("")
        (mnt / "pins/firefox").write_text("Firefox\n")
        (mnt / "clip/now").write_text("secret-clipboard-token\n")
        (mnt / "locket/keys").write_text("secret-gpg-fingerprint\n")
        (mnt / "ctl").write_text("")
        return mnt

    def test_zoriafs_safe_read_tree_and_private_exclusion(self):
        mnt = self._make_fake_zoriafs()
        server, nox, hello = self.start([
            {"tool": "ls", "args": {"path": "/zoria"}},
            {"tool": "ls", "args": {"path": "/zoria/win"}},
            {"tool": "read", "args": {"path": "/zoria/win/current/app"}},
            {"tool": "grep", "args": {"pattern": "secret", "path": "/zoria"}},
            {"tool": "read", "args": {"path": "/zoria/clip/now"}},
            {"tool": "read", "args": {"path": "/zoria/locket/keys"}},
            {"tool": "read", "args": {"path": str(mnt / "clip/now")}},
            {"tool": "write", "args": {"path": "/zoria/workspace", "content": "4"}},
            {"content": "checked zoriafs"},
        ], "--zoriafs", str(mnt), "--outside", "allow")
        self.assertTrue(hello["zoriafs"])
        evs = self.turn(nox, "inspect zoriafs", lambda ev: self.fail("reads and private blocks must not ask: " + str(ev)))
        offered = {f["function"]["name"] for f in server.requests[0]["tools"]}
        self.assertIn("zoria", offered)
        results = [m["content"] for m in server.requests[-1]["messages"] if m["role"] == "tool"]
        self.assertIn("README", results[0])
        self.assertIn("win/", results[0])
        for secret_dir in ("clip", "locket", "ctl", "nox"):
            self.assertNotIn(secret_dir, results[0])
        self.assertIn("current/", results[1])
        self.assertNotIn("inaccessible", results[1])
        self.assertIn("weles", results[2])
        self.assertEqual(results[3], "(no matches)")
        self.assertIn("private ZORIAFS path", results[4])
        self.assertIn("private ZORIAFS path", results[5])
        self.assertIn("private ZORIAFS path", results[6])
        self.assertIn("read-only through file tools", results[7])
        files = [e["path"] for e in evs if e["ev"] == "file"]
        self.assertIn("/zoria", files)
        self.assertIn("/zoria/win/2/app", files)
        nox.close()

    def test_zoria_tool_controls_require_approval_and_toggle_off(self):
        mnt = self._make_fake_zoriafs()
        server, nox, _ = self.start([
            {"tool": "zoria", "args": {"path": "workspace"}},
            {"tool": "zoria", "args": {"path": "workspace", "value": "3"}},
            {"tool": "zoria", "args": {"path": "pins/weles", "op": "touch"}},
            {"tool": "zoria", "args": {"path": "tasks/buy-milk.m1", "op": "rm"}},
            {"tool": "zoria", "args": {"path": "clip/now", "value": "hack"}},
            {"tool": "zoria", "args": {"path": "ctl", "value": "lock"}},
            {"content": "controls tested"},
            {"tool": "read", "args": {"path": "/zoria/workspace"}},
            {"content": "off now"},
        ], "--zoriafs", str(mnt))
        approvals = []
        self.turn(nox, "adjust desktop", lambda ev: (approvals.append((ev["name"], ev["text"])),
                                                     nox.cmd(cmd="approve", id=ev["id"], answer="once")))
        self.assertEqual(len(approvals), 3, approvals)
        self.assertTrue(all(name == "zoria" for name, _ in approvals))
        self.assertEqual((mnt / "workspace").read_text(), "3\n")
        self.assertTrue((mnt / "pins/weles").exists())
        self.assertFalse((mnt / "tasks/buy-milk.m1").exists())
        self.assertEqual((mnt / "clip/now").read_text(), "secret-clipboard-token\n")
        results = [m["content"] for m in server.requests[6]["messages"] if m["role"] == "tool"]
        self.assertIn("not an agent-allowed ZORIAFS control", results[4])
        self.assertIn("not an agent-allowed ZORIAFS control", results[5])

        # Live disable via stdin command (as when Settings -> NOX -> noxInZoriafs is switched off)
        nox.cmd(cmd="zoriafs", path="")
        h2 = nox.until(lambda e: e["ev"] == "hello")[-1]
        self.assertFalse(h2["zoriafs"])
        self.turn(nox, "try reading after off", lambda ev: self.fail("disabled /zoria must not ask: " + str(ev)))
        offered_after = {f["function"]["name"] for f in server.requests[-1]["tools"]}
        self.assertNotIn("zoria", offered_after)
        last_tool = [m["content"] for m in server.requests[-1]["messages"] if m["role"] == "tool"][-1]
        self.assertIn("switched off", last_tool)
        nox.close()

    @unittest.skipUnless(bwrap_works(), "bwrap cannot make a sandbox here")
    def test_bash_mounts_safe_zoriafs_readonly(self):
        mnt = self._make_fake_zoriafs()
        server, nox, _ = self.start([
            {"tool": "bash", "args": {"cmd": "cat /zoria/win/2/app"}},
            {"tool": "bash", "args": {"cmd": 'echo "$ZORIA_FS"; test ! -e /zoria/clip && test ! -e /zoria/locket && echo private-hidden; (echo 9 > /zoria/workspace) 2>/dev/null || echo ro-ok'}},
            {"content": "done"},
        ], "--zoriafs", str(mnt))
        self.turn(nox, "check bash zoria", lambda ev: nox.cmd(cmd="approve", id=ev["id"], answer="once"))
        results = [m["content"] for m in server.requests[-1]["messages"] if m["role"] == "tool"]
        self.assertIn("weles", results[0])
        self.assertIn("/zoria", results[1])
        self.assertIn("private-hidden", results[1])
        self.assertIn("ro-ok", results[1])
        self.assertEqual((mnt / "workspace").read_text(), "2\n")
        nox.close()


if __name__ == "__main__":
    unittest.main()
