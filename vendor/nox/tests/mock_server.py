"""A stand-in for llama-server, for NOX's tests (tests/test_nox.py): /v1/models, /props and a streamed
/v1/chat/completions that answers from a script instead of a model, and keeps every request it got. The user's real
model (noumen) is never started by a test.

    server = MockLlama([{"content": "hello"}, {"tool": "read", "args": {"path": "a.txt"}}, ...]).start()
    ... server.url ... server.requests ... server.stop()

A scripted reply: {"content": str} and/or {"reasoning": str}, {"tool": name, "args": dict | raw str} (or "tools": [...]
for several calls), "timed" (progress and timings a piece, as llama-server gives when asked), "finish" (default stop / tool_calls), "delay" (seconds between chunks), "error" (an in-stream error),
"hang" (seconds of silence before the end), "drop" (the connection closes without an end), "refusal": str.
"""
import json
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


class MockLlama:
    def __init__(self, script, model="mock-model", n_ctx=8192, router=None, ollama=None):
        self.script = list(script)
        self.router = dict(router or {})      # router-mode llama-server: model name -> "loaded" | "unloaded" (GET /models)
        self.ollama = list(ollama or [])      # Ollama: the models in memory (GET /api/ps)
        self.unloads = []                     # what was asked to go, in order
        self.model, self.n_ctx = model, n_ctx
        self.requests = []
        self.auth = []          # the Authorization header of each request (a hosted provider's key; none for a local server)
        self.gets = []          # every GET path asked for
        self.model_path = ""    # /props: the model's file
        self.show = {}          # Ollama: /api/show
        self.lock = threading.Lock()

    @property
    def url(self):
        return f"http://127.0.0.1:{self.httpd.server_address[1]}"

    def start(self, port=0):
        mock = self

        class Handler(BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.0"

            def log_message(self, *a):
                pass

            def json(self, obj, status=200):
                body = json.dumps(obj).encode()
                self.send_response(status)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

            def do_GET(self):
                mock.gets.append(self.path)
                if self.path == "/v1/models":
                    return self.json({"data": [{"id": mock.model, "meta": {"n_ctx": mock.n_ctx}}]})
                if self.path == "/models" and mock.router:
                    return self.json({"data": [{"id": m, "status": {"value": v}} for m, v in mock.router.items()]})
                if self.path == "/api/ps" and mock.ollama:
                    return self.json({"models": [{"name": m, "model": m} for m in mock.ollama]})
                if self.path == "/props":
                    if mock.show:
                        return self.json({"error": "not found"}, 404)
                    return self.json({"total_slots": 1, "model_path": mock.model_path, "default_generation_settings": {"n_ctx": mock.n_ctx}})
                self.json({"error": "not found"}, 404)

            def do_POST(self):
                body = json.loads(self.rfile.read(int(self.headers.get("Content-Length", 0))) or b"{}")
                if self.path == "/models/unload" and body.get("model") in mock.router:
                    mock.router[body["model"]] = "unloaded"
                    mock.unloads.append(body["model"])
                    return self.json({"success": True})
                if self.path == "/api/generate" and body.get("keep_alive") == 0 and body.get("model") in mock.ollama:
                    mock.ollama.remove(body["model"])
                    mock.unloads.append(body["model"])
                    return self.json({"model": body["model"], "done": True, "done_reason": "unload"})
                if self.path == "/api/show":
                    return self.json(mock.show, 200 if mock.show else 404)
                with mock.lock:
                    mock.requests.append(body)
                    mock.auth.append(self.headers.get("Authorization", ""))
                    reply = mock.script.pop(0) if mock.script else {"content": "(the script is over)"}
                if reply.get("status"):
                    return self.json({"error": {"code": reply["status"], "message": reply.get("message", "error")}}, reply["status"])
                self.send_response(200)
                self.send_header("Content-Type", "text/event-stream")
                self.end_headers()
                delay = reply.get("delay", 0)

                def send(obj):
                    self.wfile.write(b"data: " + json.dumps(obj).encode() + b"\n\n")
                    self.wfile.flush()
                    if delay:
                        time.sleep(delay)
                said = 0
                try:
                    if reply.get("timed"):                  # llama-server's return_progress
                        for n in (2000, 2200, 2411):
                            send({"choices": [{"delta": {}}], "prompt_progress": {"total": 2411, "cache": 2000, "processed": n, "time_ms": (n - 2000) * 2.4}})
                    if reply.get("refusal"):
                        send({"choices": [{"delta": {"refusal": reply["refusal"]}}]})
                    if reply.get("reasoning"):
                        send({"choices": [{"delta": {"reasoning_content": reply["reasoning"]}}]})
                    for part in [reply["content"][i:i + 7] for i in range(0, len(reply.get("content", "")), 7)]:
                        said += 1
                        send({"choices": [{"delta": {"content": part}}],
                              **({"timings": {"cache_n": 2000, "prompt_n": 411, "prompt_ms": 1000.0, "predicted_n": said, "predicted_ms": said * 29.4}} if reply.get("timed") else {})})
                    tools = reply.get("tools") or ([{"tool": reply["tool"], "args": reply.get("args", {})}] if "tool" in reply else [])
                    for i, t in enumerate(tools):
                        raw = t["args"] if isinstance(t["args"], str) else json.dumps(t["args"])
                        send({"choices": [{"delta": {"tool_calls": [{"index": i, "id": f"call_{len(mock.requests)}_{i}",
                                                                      "function": {"name": t["tool"], "arguments": ""}}]}}]})
                        for k in range(0, len(raw), 9):
                            send({"choices": [{"delta": {"tool_calls": [{"index": i, "function": {"arguments": raw[k:k + 9]}}]}}]})
                    if reply.get("hang"):
                        time.sleep(reply["hang"])
                    if reply.get("drop"):
                        return
                    if reply.get("error"):
                        send({"error": {"code": 500, "message": reply["error"]}})
                        return
                    finish = reply.get("finish") or ("tool_calls" if tools else "stop")
                    send({"choices": [{"delta": {}, "finish_reason": finish}],
                          "timings": {"cache_n": 100, "prompt_n": 40, "prompt_ms": 400.0, "predicted_n": 12, "predicted_ms": 900.0}})
                    self.wfile.write(b"data: [DONE]\n\n")
                except (BrokenPipeError, ConnectionResetError):
                    pass                                    # the client stopped reading (NOX's stop)

        self.httpd = ThreadingHTTPServer(("127.0.0.1", port), Handler)
        self.httpd.daemon_threads = True
        threading.Thread(target=self.httpd.serve_forever, daemon=True).start()
        return self

    def stop(self):
        self.httpd.shutdown()
        self.httpd.server_close()


if __name__ == "__main__":
    # tests/bin/llama-server runs this in place of the real program: `-m FILE --port N` and whatever else is ignored.
    import sys
    args = sys.argv[1:]
    port = int(args[args.index("--port") + 1]) if "--port" in args else 8080
    model = args[args.index("-m") + 1].split("/")[-1].removesuffix(".gguf") if "-m" in args else "mock-model"
    if "--ollama" in args:                      # tests/bin/ollama serve: one model in memory, as after a request
        mock = MockLlama([{"content": "hello from the stand-in ollama"}] * 50, model="mock-ollama", ollama=["mock-ollama"])
    else:
        mock = MockLlama([{"content": "hello from the stand-in"}] * 50, model=model)
    mock.start(port=port)
    try:
        while True:
            time.sleep(3600)
    except KeyboardInterrupt:
        pass
