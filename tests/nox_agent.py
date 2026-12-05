"""NOX's modes, permissions, folder and model (ROADMAP 25) in a private labwc session: the panel finds the models on
disk and the servers that answer, starts one (tests/bin/llama-server, a stand-in: never the real program or a real
model), talks to it, changes what it is for and what it may do, and stops the model again. In desktop mode an action
it had approved brings the desktop's new state back with it.

    python3 tests/nox_agent.py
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

SHOTS = ROOT / ".work/shots"
fails = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def main():
    if not (ROOT / "bin/revish-nox").exists():
        subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--only", "nox"], check=True)
    SHOTS.mkdir(parents=True, exist_ok=True)
    tmp = Path(tempfile.mkdtemp(prefix="revish-nox-agent-"))
    (tmp / "models").mkdir()
    (tmp / "models/tiny-q4.gguf").write_text("not a model")
    (tmp / "models/mmproj-tiny.gguf").write_text("a projector")
    (tmp / "project").mkdir()
    url = f"http://127.0.0.1:{free_port()}"
    extra = {"config.noxServer": url, "config.noxModelDirs": str(tmp / "models"), "config.noxServerArgs": "--jinja"}
    with session("GHOST", extra=extra, env_extra={"REVISH_NOX_ONLY_SERVER": "1", "REVISH_NOX_MODEL_DIRS": str(tmp / "models")}) as env:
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
        s = wait(lambda s: s.get("models") == ["tiny-q4"])
        check(s.get("models") == ["tiny-q4"] and s.get("servers") == [] and s.get("llama"), f"the panel finds the model on disk, no server answers yet ({s.get('models')}, {s.get('servers')})")
        check((s.get("mode"), s.get("policy")) == ("general", {"write": "ask", "exec": "ask", "outside": "ask"}), "it starts as it is set: general, everything asks")

        check(call("nox", "startModel", "tiny-q4") == "true", "START on that file")
        s = wait(lambda s: s.get("servers") and s.get("starting") == "", 40)
        check(s.get("serving") and [x["url"] for x in s.get("servers", [])] == [url] and s["servers"][0]["model"] == "tiny-q4",
              f"llama-server (the stand-in) is up at the address in the settings ({s.get('servers')})")
        call("nox", "send", "hello")
        s = wait(lambda s: any("stand-in" in m.get("text", "") for m in s.get("messages", [])), 40)
        check(s.get("connected") and s.get("model") == "tiny-q4" and any("stand-in" in m.get("text", "") for m in s.get("messages", [])), "and NOX talks to it")
        wait(lambda s: not s.get("busy"))

        call("nox", "mode", "desktop")
        s = wait(lambda s: s.get("mode") == "desktop")
        check(s.get("mode") == "desktop" and s.get("messages") == [], "DESKTOP: another job, a new conversation")
        call("nox", "cycle", "noxWrite")
        call("nox", "cycle", "noxExec")
        call("nox", "cycle", "noxExec")
        s = wait(lambda s: s.get("policy", {}).get("exec") == "never")
        check(s.get("policy") == {"write": "allow", "exec": "never", "outside": "ask"}, f"a click on a permission reaches the engine at once ({s.get('policy')})")
        call("nox", "workspace", str(tmp / "project"))
        s = wait(lambda s: s.get("workspace") == str(tmp / "project"))
        check(s.get("workspace") == str(tmp / "project"), "the folder it works in is the one chosen")

        time.sleep(0.8)
        subprocess.run(["grim", str(SHOTS / "nox-agent.png")], env=env, check=True)
        # the desktop agent's own actions: a window of the list it was shown, an installed application; nothing else
        subprocess.Popen(["foot", "-T", "victim"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        md = ""
        t0 = time.time()
        while time.time() - t0 < 15 and "foot" not in md:
            time.sleep(0.5)
            md = call("nox", "desktop")
        line = next((ln for ln in md.splitlines() if "foot" in ln), "")
        check(line[:2] in ("1.", "2.") and "window:focus:N" in md and "launch:ID" in md, f"desktop.md numbers the windows and names the two kinds of action ({line!r})")
        n = line.split(".")[0]
        check(call("nox", "allows", f"window:close:{n}") == "true" and call("nox", "allows", "window:close:99") == "false"
              and call("nox", "allows", "launch:../../bin/sh") == "false" and call("nox", "allows", "launch:no-such-application") == "false"
              and call("nox", "allows", "cmd:rm -rf ~") == "false", "a window of the list is allowed; a made-up one, a path, a command are not")
        call("nox", "inject", json.dumps({"ev": "action", "id": "c8", "action": f"window:close:{n}"}))
        gone = False
        t0 = time.time()
        while time.time() - t0 < 8 and not gone:
            time.sleep(0.4)
            gone = "foot" not in call("nox", "desktop")
        check(gone, "window:close:N closed that window")

        # desktop mode: an approved action answers with the desktop as it is afterwards
        call("nox", "inject", json.dumps({"ev": "action", "id": "c9", "action": "workspace:2"}))
        time.sleep(1.5)
        journal = Path(env["XDG_STATE_HOME"]) / "revish/nox/journal.md"
        check(journal.exists() and "workspace 2" in journal.read_text() and "started the model tiny-q4" in journal.read_text(), "what it did and the model it started are in the journal")

        call("nox", "stopModel")
        s = wait(lambda s: not s.get("serving") and s.get("servers") == [], 20)
        check(not s.get("serving") and s.get("servers") == [], "STOP ends the model; nothing answers any more")
    left = subprocess.run(["pgrep", "-f", f"nox_mock_server.py.*{url.rsplit(':', 1)[1]}"], capture_output=True, text=True).stdout.split()
    check(not left, "and no stand-in is left behind")
    print("nox agent: all good" if not fails else f"nox agent: {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
