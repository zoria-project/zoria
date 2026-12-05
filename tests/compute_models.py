"""SYSADMIN → COMPUTE → AI (ROADMAP 28) in a private labwc session: the models on disk and the servers that answer;
GET MODELS finds a repository, lists its GGUF files and downloads one into the models folder; SET UP AND START picks
llama-server's options and starts it. Hugging Face is a stand-in on this machine (REVISH_HF_BASE) and llama-server is
tests/bin/llama-server: nothing leaves the computer and no real model is touched.

    python3 tests/compute_models.py
"""
import json
import socket
import subprocess
import sys
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from lsession import ROOT, session  # noqa: E402

SHOTS = ROOT / ".work/shots"
fails = []
BODY = b"GGUF" + b"\0" * (3 * 1024 * 1024)          # a "model": 3 MB of nothing
asked = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        fails.append(what)


class Hub(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.0"

    def log_message(self, *a):
        pass

    def do_GET(self):
        asked.append(self.path)
        path = self.path.split("?")[0]
        if path == "/api/models":
            body = json.dumps([{"id": "someone/tiny-coder-GGUF", "downloads": 12345, "likes": 67, "lastModified": "2026-11-30T10:00:00.000Z"},
                               {"id": "other/huge-GGUF", "downloads": 99, "likes": 1, "lastModified": "2026-10-01T10:00:00.000Z"}]).encode()
        elif path == "/api/models/someone/tiny-coder-GGUF/tree/main":
            body = json.dumps([{"type": "file", "path": "README.md", "size": 10},
                               {"type": "file", "path": "tiny-coder-Q4_K_M.gguf", "size": 100, "lfs": {"size": len(BODY)}},
                               {"type": "file", "path": "mmproj-tiny-coder.gguf", "size": 5},
                               {"type": "file", "path": "tiny-coder-Q8_0.gguf", "size": 100, "lfs": {"size": 2 * len(BODY)}}]).encode()
        elif path == "/someone/tiny-coder-GGUF/resolve/main/tiny-coder-Q4_K_M.gguf":
            body = BODY
        else:
            self.send_response(404)
            self.end_headers()
            return
        self.send_response(200)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def main():
    if not (ROOT / "bin/revish-nox").exists():
        subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--only", "nox"], check=True)
    SHOTS.mkdir(parents=True, exist_ok=True)
    tmp = Path(tempfile.mkdtemp(prefix="revish-compute-"))
    models = tmp / "models"
    hub = ThreadingHTTPServer(("127.0.0.1", 0), Hub)
    threading.Thread(target=hub.serve_forever, daemon=True).start()
    url = f"http://127.0.0.1:{free_port()}"
    extra = {"config.noxServer": url, "config.noxDownloadDir": str(models)}
    env_extra = {"REVISH_NOX_ONLY_SERVER": "1", "REVISH_NOX_MODEL_DIRS": str(models), "REVISH_HF_BASE": f"http://127.0.0.1:{hub.server_address[1]}"}
    try:
        with session("STANDARD", extra=extra, env_extra=env_extra) as env:
            def call(*a):
                return subprocess.run(["qs", "-p", str(ROOT), "ipc", "call", *a], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

            def st():
                try:
                    return json.loads(call("admin", "state") or "{}")
                except ValueError:
                    return {}

            def wait(cond, seconds=30):
                t0 = time.time()
                while time.time() - t0 < seconds:
                    s = st()
                    if cond(s):
                        return s
                    time.sleep(0.4)
                return st()

            call("action", "run", "ui:admin")
            time.sleep(3)
            check(call("admin", "view", "aimodels") == "true", "COMPUTE has an AI part")
            s = wait(lambda s: s.get("view") == "aimodels" and not s.get("loading"))
            check(s.get("category") == "compute" and s.get("rows") == [] and "GET MODELS" in s.get("hint", "") and "nothing is serving" in s.get("info", ""),
                  f"no model here yet, and it says how to get one ({s.get('hint')!r}, {s.get('info')!r})")

            call("admin", "globalAction", "GET MODELS")
            s = wait(lambda s: s.get("view") == "aiget" and not s.get("loading"))
            check(s.get("rows") == [] and not asked, "GET MODELS: nothing is asked of the hub by opening the view")
            call("admin", "globalAction", "SEARCH…")
            call("admin", "answer", "tiny coder")
            s = wait(lambda s: len(s.get("rows", [])) == 2)
            check([r[3] for r in s.get("rows", [])] == ["someone/tiny-coder-GGUF", "other/huge-GGUF"] and any("search=tiny" in a for a in asked),
                  f"SEARCH… lists the repositories the hub answers with ({[r[3] for r in s.get('rows', [])]})")
            call("admin", "rowAction", "0", "FILES")
            s = wait(lambda s: s.get("view") == "aifiles" and len(s.get("rows", [])) == 2)
            check([r[2] for r in s.get("rows", [])] == ["tiny-coder-Q4_K_M.gguf", "tiny-coder-Q8_0.gguf"] and s["rows"][0][0] == "3 MB",
                  f"FILES: its GGUF files with their sizes, no projector, no README ({s.get('rows')})")
            time.sleep(0.8)
            subprocess.run(["grim", str(SHOTS / "compute-files.png")], env=env, check=True)
            call("admin", "rowAction", "0", "DOWNLOAD")
            got = models / "tiny-coder-Q4_K_M.gguf"
            t0 = time.time()
            while time.time() - t0 < 30 and not got.exists():
                time.sleep(0.3)
            check(got.exists() and got.read_bytes() == BODY and not list(models.glob("*.part")), "DOWNLOAD: the file is whole in the models folder, no .part left")
            s = wait(lambda s: s.get("view") == "aimodels" and s.get("rows") and s["rows"][0][2] == "tiny-coder-Q4_K_M")
            check(s.get("rows") and s["rows"][0][1] == "3 MB" and s["rows"][0][0] == "-", f"and it is listed among the models ({s.get('rows')})")

            call("admin", "rowAction", "0", "SET UP AND START")
            s = wait(lambda s: s.get("rows") and s["rows"][0][0].startswith("serving"), 45)
            check(s.get("rows") and s["rows"][0][0] == "serving " + url.replace("http://", ""), f"SET UP AND START: it is serving at NOX's address ({s.get('rows')})")
            check("--jinja -c " in call("action", "get", "config.noxServerArgs") and call("action", "get", "config.noxModelFile") == json.dumps(str(got)),
                  f"the options it chose and the model are in the settings ({call('action', 'get', 'config.noxServerArgs')})")
            time.sleep(1)
            subprocess.run(["grim", str(SHOTS / "compute-models.png")], env=env, check=True)
            call("admin", "view", "aiservers")
            s = wait(lambda s: s.get("view") == "aiservers" and len(s.get("rows", [])) == 1)
            row = (s.get("rows") or [[""] * 6])[0]
            check(row[0].startswith(url.replace("http://", "")) and row[2].isdigit() and row[3] != "-" and row[5] == "tiny-coder-Q4_K_M",
                  f"AI SERVERS: where it serves, its process and what it holds ({row})")
            call("admin", "view", "aimodels")
            wait(lambda s: s.get("view") == "aimodels")
            call("admin", "globalAction", "STOP MODEL")
            s = wait(lambda s: s.get("rows") and s["rows"][0][0] in ("-", "chosen for NOX") and "nothing is serving" in s.get("info", ""), 30)
            check(s.get("rows") and "nothing is serving" in s.get("info", ""), "STOP MODEL: nothing is serving again")
        left = subprocess.run(["pgrep", "-f", f"nox_mock_server.py.*{url.rsplit(':', 1)[1]}"], capture_output=True, text=True).stdout.split()
        check(not left, "and no stand-in is left behind")
    finally:
        hub.shutdown()
    print("compute models: all good" if not fails else f"compute models: {len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
