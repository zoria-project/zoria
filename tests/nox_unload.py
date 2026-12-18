"""NOX lets its models go when it is done (ROADMAP 198), in a private labwc session with the idle time in seconds
(REVISH_NOX_IDLE_MS): a model NOX started (tests/bin/llama-server, a stand-in) is stopped after the last answer and
started again by the next request, which waits for it and keeps the conversation; with the setting at 0 it stays; a
server NOX did not start (a router-mode stand-in in this process) is asked to unload instead. Ollama (tests/bin/ollama,
at a free port through OLLAMA_HOST): one that already runs is only asked to unload, one NOX started is stopped when done
and started again by the next request. Never a real model, never the user's own Ollama.

    python3 tests/nox_unload.py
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
from nox_mock_server import MockLlama  # noqa: E402

fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    port = s.getsockname()[1]
    s.close()
    return port


def main():
    if not (ROOT / "bin/revish-nox").exists():
        subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--only", "nox"], check=True)
    tmp = Path(tempfile.mkdtemp(prefix="revish-nox-unload-"))
    models = tmp / "models"
    models.mkdir()
    (models / "tiny.gguf").write_text("x")
    url = f"http://127.0.0.1:{free_port()}"
    router = MockLlama([{"content": f"routed {n}"} for n in range(1, 10)], router={"routed-model": "loaded"}).start()
    extra = {"config.noxServer": url, "config.noxWorkspace": str(tmp), "config.noxUnloadAfter": 1}
    oport = free_port()
    ourl = f"http://127.0.0.1:{oport}"
    env_extra = {"REVISH_NOX_ONLY_SERVER": "1", "REVISH_NOX_MODEL_DIRS": str(models), "REVISH_NOX_IDLE_MS": "3000", "OLLAMA_HOST": f"127.0.0.1:{oport}"}
    try:
        with session("STANDARD", extra=extra, env_extra=env_extra) as env:
            def call(*a):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

            def state():
                try:
                    return json.loads(call("nox", "state") or "{}")
                except ValueError:
                    return {}

            def wait(cond, seconds=30):
                t0 = time.time()
                s = state()
                while time.time() - t0 < seconds and not cond(s):
                    time.sleep(0.4)
                    s = state()
                return s

            def answers(s):
                return [m["text"] for m in s.get("messages", []) if m.get("role") == "assistant"]

            def infos(s):
                return [m["text"] for m in s.get("messages", []) if m.get("role") == "info"]

            call("panel", "open", "nox")
            s = wait(lambda s: "tiny" in s.get("models", []) and s.get("llama"))
            check("tiny" in s.get("models", []), "the stand-in model file is found")
            call("nox", "startModel", "tiny")
            s = wait(lambda s: s.get("serving") and s.get("starting") == "" and any(x.get("url") == url for x in s.get("servers", [])))
            check(s.get("serving"), "NOX started its model")
            call("nox", "send", "first question")
            s = wait(lambda s: len(answers(s)) >= 1 and not s.get("busy"))
            check(answers(s)[:1] == ["hello from the stand-in"], "it answered")
            s = wait(lambda s: not s.get("serving"), 15)
            if s.get("serving"):
                print({k: s.get(k) for k in ("serving", "idleStopped", "busy", "starting", "requests", "error")}, infos(s), flush=True)
                print(subprocess.run(["qs", "-p", str(ROOT), "log"], env=env, capture_output=True, text=True).stdout[-3000:])
            check(not s.get("serving") and s.get("idleStopped", "").endswith("tiny.gguf"), "idle: the model it started was stopped")
            check(any("left memory" in t for t in infos(s)), "and the conversation says so")
            gone = subprocess.run(["pgrep", "-f", "nox_mock_server.py.*" + url.rsplit(":", 1)[1]], capture_output=True).returncode != 0
            check(gone, "the stand-in server process is gone")

            ups = sum("the model is up" in t for t in infos(s))
            call("nox", "send", "second question")
            s = wait(lambda s: len(answers(s)) >= 2 and not s.get("busy") and not s.get("pending"), 40)
            check(len(answers(s)) == 2 and s.get("serving"), "the next request starts it again and is answered once it is up")
            if len(answers(s)) != 2:
                print({k: s.get(k) for k in ("serving", "idleStopped", "busy", "starting", "requests", "error", "pending", "servers")}, s.get("messages")[-4:], flush=True)
            check(s.get("idleStopped") == "" and sum("the model is up" in t for t in infos(s)) == ups, "the engine kept its conversation (not restarted)")
            check(s.get("requests") == 2, "both requests reached a model")

            s = wait(lambda s: not s.get("serving"), 15)
            check(not s.get("serving"), "idle again: stopped again")
            call("action", "setting", "config.noxUnloadAfter", "0")
            time.sleep(1)
            call("nox", "send", "third question")
            s = wait(lambda s: len(answers(s)) >= 3 and not s.get("busy") and not s.get("pending"), 40)
            check(len(answers(s)) == 3, "and back for the third question")
            time.sleep(6)
            check(state().get("serving"), "with the setting at 0 the model stays")

            call("nox", "stopModel")
            wait(lambda s: not s.get("serving"), 15)
            call("action", "setting", "config.noxUnloadAfter", "1")
            call("action", "setting", "config.noxServer", router.url)
            time.sleep(1)
            n = len(answers(state()))
            call("nox", "send", "to the router")
            s = wait(lambda s: len(answers(s)) > n and not s.get("busy"))
            t0 = time.time()
            while time.time() - t0 < 15 and not router.unloads:
                time.sleep(0.3)
            check(router.unloads == ["routed-model"], f"a server it did not start is asked to unload ({router.unloads})")
            s = wait(lambda s: any("routed-model left memory" in t for t in infos(s)), 5)
            check(any("routed-model left memory" in t for t in infos(s)), "and the conversation says so")
            check(not s.get("serving"), "nothing was started for it")

            # Ollama already running (a service, as on most machines): used, asked to unload, never stopped nor doubled
            running = MockLlama([{"content": "from the running ollama"}] * 5, model="svc", ollama=["svc"]).start(port=oport)
            try:
                s = state()
                check(s.get("ollamaUrl") == ourl and s.get("ollama"), f"Ollama's address comes from OLLAMA_HOST ({s.get('ollamaUrl')})")
                call("action", "setting", "config.noxServer", ourl)
                time.sleep(1)
                n = len(answers(state()))
                call("nox", "send", "to the running ollama")
                s = wait(lambda s: len(answers(s)) > n and not s.get("busy") and not s.get("pending"), 40)
                check(answers(s)[-1:] == ["from the running ollama"] and not s.get("ollamaServing"), "a running Ollama is used as it is, no second one started")
                if answers(s)[-1:] != ["from the running ollama"]:
                    print({k: s.get(k) for k in ("serving", "ollamaServing", "busy", "starting", "error", "pending", "servers", "connected")}, s.get("messages")[-4:], flush=True)
                t0 = time.time()
                while time.time() - t0 < 15 and not running.unloads:
                    time.sleep(0.3)
                check(running.unloads == ["svc"], f"idle: its models are let go ({running.unloads})")
                check(subprocess.run(["pgrep", "-f", f"nox_mock_server.py --ollama --port {oport}"], capture_output=True).returncode != 0, "and no stand-in ollama was started")
            finally:
                running.stop()

            # Ollama not running: NOX starts it for the request, stops it when done, starts it again for the next one
            time.sleep(1)
            n = len(answers(state()))
            call("nox", "send", "start ollama for this")
            s = wait(lambda s: len(answers(s)) > n and not s.get("busy") and not s.get("pending"), 40)
            check(answers(s)[-1:] == ["hello from the stand-in ollama"] and s.get("ollamaServing"), "NOX started Ollama and the request waited for it")
            if answers(s)[-1:] != ["hello from the stand-in ollama"]:
                print({k: s.get(k) for k in ("serving", "ollamaServing", "busy", "starting", "error", "pending", "servers", "connected")}, s.get("messages")[-4:], flush=True)
            s = wait(lambda s: not s.get("ollamaServing"), 15)
            check(not s.get("ollamaServing") and s.get("idleStopped") == "ollama", "idle: the Ollama it started is stopped")
            check(any("Ollama and its models left memory" in t for t in infos(s)), "and the conversation says so")
            time.sleep(1)
            check(subprocess.run(["pgrep", "-f", f"nox_mock_server.py --ollama --port {oport}"], capture_output=True).returncode != 0, "the stand-in ollama process is gone")
            n = len(answers(s))
            call("nox", "send", "and again")
            s = wait(lambda s: len(answers(s)) > n and not s.get("busy") and not s.get("pending"), 40)
            check(len(answers(s)) == n + 1 and s.get("ollamaServing"), "the next request starts it again")
            call("nox", "stopModel")
            s = wait(lambda s: not s.get("ollamaServing"), 15)
            check(not s.get("ollamaServing"), "STOP stops it")
    finally:
        router.stop()
    print("nox unload: all good" if not fails else f"nox unload: {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
