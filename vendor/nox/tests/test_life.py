"""NOX as a program among others: one window for all who ask, what the desktop hands it, a model it starts, lets go when
idle and starts again, and an address that is not yours. On a bus and in a home of its own, off the screen, with stand-ins
for llama-server and Ollama (tests/bin); no real model, server or keyring is touched."""
import json
import os
import signal
import socket
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from mock_server import MockLlama

NOX = os.environ.get("NOX_BIN") or str(HERE.parent / "bin/nox")


def looped_gguf(path, loops=4, most=4):
    """A header of a looped model (Dory 2.0's keys) and no weights."""
    import struct
    def t(x): return struct.pack("<Q", len(x)) + x.encode()
    def u32(k, v): return t(k) + struct.pack("<II", 4, v)
    def text(k, v): return t(k) + struct.pack("<I", 8) + t(v)
    kv = [text("general.architecture", "dory2"), u32("dory2.block_count", 4), u32("dory2.context_length", 65536),
          u32("dory2.num_loops", loops), u32("dory2.loop_conditioning.max_loops", most), text("dory2.recurrent_kv_cache_mode", "per_loop")]
    path.write_bytes(b"GGUF" + struct.pack("<IQQ", 3, 0, len(kv)) + b"".join(kv))


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def answers(port):
    with socket.socket() as s:
        s.settimeout(1)
        return s.connect_ex(("127.0.0.1", port)) == 0


class Life(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory(prefix="nox-life-")
        self.addCleanup(t.cleanup)
        self.d = Path(t.name)
        self.bus = subprocess.Popen(["dbus-daemon", "--session", "--nofork", "--print-address"], stdout=subprocess.PIPE, text=True)
        self.addCleanup(self.bus.wait)
        self.addCleanup(self.bus.terminate)
        self.env = {k: v for k, v in os.environ.items() if not k.startswith(("ZORIA_", "REVISH_", "ZAIAC_", "NOX_", "OLLAMA_"))}
        self.env.update(HOME=str(self.d), XDG_CONFIG_HOME=str(self.d / "config"), XDG_STATE_HOME=str(self.d / "state"), XDG_DATA_HOME=str(self.d / "data"), XDG_RUNTIME_DIR=str(self.d),
                        QT_QPA_PLATFORM="offscreen", DBUS_SESSION_BUS_ADDRESS=self.bus.stdout.readline().strip(), ZORIA_NOX_ONLY_SERVER="1", ZORIA_NOX_MODEL_DIRS=str(self.d / "models"),
                        ZORIA_TEST="1", PATH=f"{HERE / 'bin'}:{os.environ['PATH']}", OLLAMA_HOST=f"127.0.0.1:{free_port()}")
        (self.d / "models").mkdir()
        (self.d / "work").mkdir()

    def settings(self, **kw):
        (self.d / "config/nox").mkdir(parents=True, exist_ok=True)
        (self.d / "config/nox/nox.ini").write_text("[General]\n" + "".join(f"{k}={v}\n" for k, v in {"workspace": self.d / "work", **kw}.items()))

    def start(self, *args, stdin=None):
        p = subprocess.Popen([NOX, *args], env=self.env, stdin=subprocess.PIPE if stdin else subprocess.DEVNULL, text=True)
        if stdin:
            p.stdin.write(stdin)
            p.stdin.close()

        def end():
            if p.poll() is None:
                p.terminate()
            p.wait(10)
        self.addCleanup(end)
        return p

    def run_(self, *args, **kw):
        return subprocess.run([NOX, *args], env=self.env, capture_output=True, text=True, timeout=20, **kw)

    def state(self):
        return json.loads(self.run_("--state").stdout)

    def until(self, f, seconds=25):
        end = time.time() + seconds
        while time.time() < end:
            s = self.state()
            if s and f(s):
                return s
            time.sleep(0.15)
        self.fail("it did not come to that: " + json.dumps(self.state())[-1500:])

    def said(self, s, role="assistant"):
        return [m["text"] for m in s["messages"] if m["role"] == role]

    def test_one_window_for_all(self):
        server = MockLlama([{"content": "It is a list."}, {"content": "Still here."}]).start()
        self.addCleanup(server.stop)
        self.settings(server=server.url)
        self.assertEqual(self.state(), {})
        self.assertEqual(self.run_("--hide").returncode, 0)                   # never starts one
        self.assertEqual(self.state(), {})
        (self.d / "work/list.txt").write_text("milk\n")
        p = self.start(str(self.d / "work/list.txt"))
        self.until(lambda s: s["attachments"] == ["list.txt"] and s["open"])
        more = {"attach": [{"name": "selection", "text": "bread, and a comma"}], "send": "What is this?"}
        self.assertEqual(self.run_("--take", input=json.dumps(more)).returncode, 0)
        s = self.until(lambda s: self.said(s) and not s["busy"])
        self.assertEqual(s["messages"][0]["attached"], ["list.txt", "selection"])
        sent = server.requests[0]["messages"][-1]["content"]
        self.assertTrue("milk" in sent and "bread, and a comma" in sent and sent.endswith("What is this?"))
        # closed, it keeps the conversation; asked again, it goes on
        self.run_("--toggle")
        self.assertFalse(self.until(lambda s: not s["open"])["open"])
        time.sleep(0.4)
        self.assertIsNone(p.poll())
        self.run_("--ask", "And", "now?")
        self.until(lambda s: self.said(s) == ["It is a list.", "Still here."] and s["open"])
        self.assertEqual(self.run_("--take", input="nonsense").returncode, 2)
        self.assertEqual(self.run_("--what").returncode, 2)

    def test_many_at_once(self):
        server = MockLlama([]).start()
        self.addCleanup(server.stop)
        self.settings(server=server.url)
        for i in range(5):
            (self.d / f"work/{i}.txt").write_text(str(i))
        ps = [self.start(str(self.d / f"work/{i}.txt")) for i in range(5)]
        s = self.until(lambda s: len(s["attachments"]) == 5)                  # none is lost, whoever came first
        self.assertEqual(sorted(s["attachments"]), [f"{i}.txt" for i in range(5)])
        time.sleep(0.5)
        self.assertEqual(sorted(str(p.poll()) for p in ps), ["0"] * 4 + ["None"])

    def test_with_nothing_to_keep_it_ends_when_closed(self):
        self.settings(server=f"http://127.0.0.1:{free_port()}")
        p = self.start()
        self.until(lambda s: s["open"])
        self.run_("--hide")
        self.assertEqual(p.wait(10), 0)

    def test_a_model_comes_and_goes(self):
        port = free_port()
        (self.d / "models/small.gguf").write_bytes(b"GGUF")
        self.settings(server=f"http://127.0.0.1:{port}", modelFile=self.d / "models/small.gguf", autoStart="true", unloadAfter=1)
        self.env["ZORIA_NOX_IDLE_MS"] = "1500"
        p = self.start()
        time.sleep(1)                                                        # it has looked at what there is
        self.assertFalse(answers(port))                                       # nothing is started before it is asked
        self.run_("--ask", "hello")
        s = self.until(lambda s: self.said(s) and not s["busy"])
        self.assertEqual((self.said(s, "user"), s["serving"]), (["hello"], True))
        s = self.until(lambda s: s["idleStopped"] and not s["serving"])       # idle: it leaves memory
        self.assertFalse(answers(port))
        self.run_("--ask", "again")                                           # and comes back for the next message
        s = self.until(lambda s: len(self.said(s)) == 2 and not s["busy"])
        self.assertEqual(self.said(s, "user"), ["hello", "again"])
        self.assertEqual(self.said(s, "error"), [])
        self.assertTrue(answers(port))
        p.send_signal(signal.SIGKILL)                                         # however NOX ends, its model ends too
        p.wait(10)
        end = time.time() + 8
        while answers(port) and time.time() < end:
            time.sleep(0.1)
        self.assertFalse(answers(port))
        journal = (self.d / "state/nox/journal.md").read_text()
        self.assertTrue("started the model small.gguf" in journal and "let the model go after 1 idle minute" in journal)

    def test_a_llama_server_of_ones_own(self):
        port = free_port()
        (self.d / "models/new.gguf").write_bytes(b"GGUF")
        own = self.d / "own/llama-server"
        own.parent.mkdir()
        own.write_text(f"#!/bin/sh\ntouch {self.d / 'own/ran'}\nexec python3 {HERE / 'mock_server.py'} \"$@\"\n")
        own.chmod(0o755)
        self.settings(server=f"http://127.0.0.1:{port}", serverProgram=own)
        ini = lambda: (self.d / "config/nox/nox.ini").read_text()
        # which program runs is the window's to set, never the desktop's
        self.run_("--take", input=json.dumps({"set": {"serverProgram": "/bin/false"}}))
        self.assertTrue(f"serverProgram={own}" in ini() and "/bin/false" not in ini())
        self.start("--take", stdin=json.dumps({"start": str(self.d / "models/new.gguf")}))
        self.until(lambda s: s["serving"] and s["starting"] == "")
        self.assertTrue((self.d / "own/ran").exists())

    def test_context_and_passes_picked_in_the_model_menu(self):
        port = free_port()
        looped_gguf(self.d / "models/dory.gguf")
        own = self.d / "own/llama-server"
        own.parent.mkdir()
        own.write_text(f"#!/bin/sh\nprintf '%s\\n' \"$@\" > {self.d / 'own/args'}\nexec python3 {HERE / 'mock_server.py'} \"$@\"\n")
        own.chmod(0o755)
        self.settings(server=f"http://127.0.0.1:{port}", serverProgram=own, ctx=51200, loops=4, lastLoop="true",
                      serverArgs='"--jinja -c 16384 --override-kv dory2.num_loops=int:2,other.key=int:7"')      # quoted: a comma in an ini value
        self.start("--take", stdin=json.dumps({"start": str(self.d / "models/dory.gguf")}))
        self.until(lambda s: s["serving"] and s["starting"] == "")
        args = (self.d / "own/args").read_text().split("\n")
        # the menu's context comes last, so it counts; the older loop count in the options goes, other overrides stay
        self.assertEqual(args[args.index("-c", args.index("-c") + 1) + 1], "51200")
        self.assertIn("other.key=int:7", args)
        self.assertIn("dory2.num_loops=int:4,dory2.recurrent_kv_cache_mode=str:last_loop", args)
        self.assertEqual(sum("num_loops" in a for a in args), 1)

    def test_what_the_desktop_may_ask_without_words(self):
        port = free_port()
        (self.d / "models/small.gguf").write_bytes(b"GGUF")
        self.settings(server=f"http://127.0.0.1:{port}")
        now = lambda: json.loads((self.d / "state/nox/now.json").read_text())
        ini = lambda: (self.d / "config/nox/nox.ini").read_text()
        # no NOX runs: it is set for later and none is started; what it may do, and its address, are not the desktop's to set
        self.run_("--take", input=json.dumps({"set": {"mode": "code", "serverArgs": "--jinja", "write": "allow", "server": "http://elsewhere.example"}}))
        self.assertEqual(self.state(), {})
        self.assertTrue("mode=code" in ini() and "serverArgs=--jinja" in ini() and "write=ask" in ini() and "elsewhere" not in ini())
        self.assertEqual((now()["mode"], now()["pid"], now()["connected"]), ("code", 0, False))
        # a model to start: NOX comes with it, and it is up without a word being sent
        p = self.start("--take", stdin=json.dumps({"start": str(self.d / "models/small.gguf")}))
        s = self.until(lambda s: s["serving"] and s["starting"] == "")
        self.assertEqual((self.said(s, "user"), s["open"]), ([], True))
        self.assertTrue(answers(port))
        self.assertEqual((now()["pid"], now()["serving"], now()["modelFile"]), (p.pid, True, str(self.d / "models/small.gguf")))
        self.run_("--hide")
        self.run_("--take", input=json.dumps({"set": {"mode": "general"}}))   # its window stays closed
        s = self.until(lambda s: s["mode"] == "general")
        self.assertFalse(s["open"])
        self.run_("--take", input=json.dumps({"do": "stopModel"}))
        self.until(lambda s: not s["serving"])
        p.terminate()                                                         # asked to end: it says so on its way
        self.assertEqual(p.wait(10), 0)
        self.assertEqual((now()["pid"], now()["busy"]), (0, False))

    def test_the_desktop_picks_a_server_that_runs_here(self):
        first = MockLlama([{"content": "from the first", "delay": 0.5}]).start()
        second = MockLlama([{"content": "from the second"}]).start()
        self.addCleanup(first.stop)
        self.addCleanup(second.stop)
        self.settings(server=first.url, model="only-there")
        ini = lambda: (self.d / "config/nox/nox.ini").read_text()
        # nowhere but here: another machine, a name that only looks like this one, something that is no web address
        for bad in ("http://192.168.1.5:8080", "http://127.0.0.1@elsewhere.example", "http://localhost.elsewhere.example", "file://localhost/etc", ""):
            self.run_("--take", input=json.dumps({"set": {"server": bad}}))
            self.assertIn(first.url, ini(), bad)
        self.start("--ask", "hello")
        self.until(lambda s: s["busy"])
        self.run_("--take", input=json.dumps({"set": {"server": second.url}}))      # in the middle of an answer: after it
        s = self.until(lambda s: s["server"] == second.url and not s["busy"])
        self.assertEqual(self.said(s), ["from the first"])
        self.run_("--ask", "and", "now?")
        s = self.until(lambda s: len(self.said(s)) == 2 and not s["busy"])
        self.assertEqual((self.said(s)[-1], self.said(s, "error")), ("from the second", []))
        self.assertTrue(second.url in ini() and "only-there" not in ini())

    def test_ollama_is_started_when_it_does_not_run(self):
        self.settings(server="http://" + self.env["OLLAMA_HOST"])
        self.start("--ask", "hello")
        s = self.until(lambda s: self.said(s) and not s["busy"], 40)
        self.assertEqual((s["serving"], self.said(s, "error")), (True, []))

    def test_an_ollama_that_runs_is_only_used(self):
        port = int(self.env["OLLAMA_HOST"].split(":")[1])
        server = MockLlama([{"content": "from the one that ran"}], ollama=["m"]).start(port=port)
        self.addCleanup(server.stop)
        self.settings(server=server.url)
        self.start("--ask", "hello")
        s = self.until(lambda s: self.said(s) and not s["busy"])
        self.assertEqual((self.said(s), s["serving"]), (["from the one that ran"], False))

    def test_a_model_from_a_file_beside_an_ollama_that_runs(self):
        port = int(self.env["OLLAMA_HOST"].split(":")[1])
        server = MockLlama([], ollama=["m"]).start(port=port)
        self.addCleanup(server.stop)
        (self.d / "models/small.gguf").write_bytes(b"GGUF")
        self.settings(server=server.url, model="only-there")
        self.start("--take", stdin=json.dumps({"start": str(self.d / "models/small.gguf")}))
        s = self.until(lambda s: s["serving"] and s["starting"] == "" and s["server"] != server.url)       # at an address of its own
        ini = (self.d / "config/nox/nox.ini").read_text()
        self.assertTrue(s["server"].startswith("http://127.0.0.1:80") and s["server"] in ini and "only-there" not in ini)
        self.run_("--ask", "hello")
        s = self.until(lambda s: self.said(s) and not s["busy"])
        self.assertEqual(self.said(s, "error"), [])
        self.assertEqual([r for r in server.requests if "messages" in r], [])                               # not a word went to Ollama
        self.assertTrue(answers(port))

    def test_an_address_elsewhere_gets_nothing(self):
        self.settings(server="http://provider.example")
        self.start("--ask", "hello")
        s = self.until(lambda s: self.said(s, "error"))
        self.assertTrue(s["blocked"] and s["to"] == "provider.example" and not s["external"])
        self.assertIn("not on your computer", self.said(s, "error")[0])


if __name__ == "__main__":
    unittest.main()
