"""NOX's window (window.cpp) with the real engine and a stand-in model server, off the screen, in a home of its own."""
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from mock_server import MockLlama

ROOT = Path(__file__).resolve().parents[1]


def gguf(path, layers=28, width=3584, ff=18944, heads=28, kv=4, cut=None, output=True):
    """A model file with a true header and no weights: the sizes of a 7B model."""
    def s(t): return struct.pack("<Q", len(t)) + t.encode()
    def u32(k, v): return s(k) + struct.pack("<II", 4, v)
    head = [s("general.architecture") + struct.pack("<I", 8) + s("qwen2"), s("general.name") + struct.pack("<I", 8) + s("Example 7B"),
            u32("qwen2.block_count", layers), u32("qwen2.embedding_length", width), u32("qwen2.feed_forward_length", ff), u32("qwen2.attention.head_count", heads),
            u32("qwen2.attention.head_count_kv", kv), u32("qwen2.context_length", 32768), u32("general.file_type", 15),
            s("tokenizer.ggml.tokens") + struct.pack("<IIQ", 9, 8, 1000) + b"".join(s(f"w{i}") for i in range(1000)),
            s("tokenizer.ggml.scores") + struct.pack("<IIQ", 9, 6, 1000) + b"\0" * 4000]
    k = width // heads * kv
    t = [("token_embd.weight", width, 152064)] + ([("output.weight", width, 152064)] if output else [])
    for b in range(layers):
        t += [(f"blk.{b}.attn_q.weight", width, width), (f"blk.{b}.attn_k.weight", width, k), (f"blk.{b}.attn_v.weight", width, k), (f"blk.{b}.attn_output.weight", width, width),
              (f"blk.{b}.ffn_gate.weight", width, ff), (f"blk.{b}.ffn_up.weight", width, ff), (f"blk.{b}.ffn_down.weight", ff, width), (f"blk.{b}.attn_norm.weight", width)]
    body = b"GGUF" + struct.pack("<IQQ", 3, len(t), len(head)) + b"".join(head)
    for name, *dims in t:
        body += s(name) + struct.pack("<I", len(dims)) + b"".join(struct.pack("<Q", d) for d in dims) + struct.pack("<IQ", 0, 0)
    Path(path).write_bytes(body[:cut] if cut else body)


def gguf_of(path, arch, values, tensors):
    """A model file of any architecture: header values (int, str, or a list of bools) and tensors' sizes, no weights."""
    def s(t): return struct.pack("<Q", len(t)) + t.encode()
    def value(v):
        if isinstance(v, str): return struct.pack("<I", 8) + s(v)
        if isinstance(v, list): return struct.pack("<IIQ", 9, 7, len(v)) + bytes(int(x) for x in v)
        return struct.pack("<II", 4, v)
    head = [s("general.architecture") + value(arch)] + [s(f"{arch}.{k}") + value(v) for k, v in values.items()]
    body = b"GGUF" + struct.pack("<IQQ", 3, len(tensors), len(head)) + b"".join(head)
    for name, *dims in tensors:
        body += s(name) + struct.pack("<I", len(dims)) + b"".join(struct.pack("<Q", d) for d in dims) + struct.pack("<IQ", 0, 0)
    Path(path).write_bytes(body)


LONG = "Done: the report has the right dates now. " + "It read each day as midnight in another time zone, so every date fell back by one. " * 3


class Window(unittest.TestCase):
    def test_the_window(self):
        with tempfile.TemporaryDirectory(prefix="nox-") as d:
            d = Path(d)
            work = d / "work"
            (work / "report").mkdir(parents=True)
            (work / "report/dates.txt").write_text("May 10\n11 May\nMay 13\n")
            (work / "report/title.txt").write_text("A report\n")
            gguf(d / "example.gguf")
            server = MockLlama([
                {"reasoning": "first a plan", "tool": "tasks", "args": {"items": "[>] read the report\n[ ] read its title\n[ ] fix the date <- 1, 2\n[ ] look again <- 3"}},
                {"tool": "read", "args": {"path": "report/dates.txt"}},
                {"tool": "read", "args": {"path": "report/title.txt"}},
                {"tool": "tasks", "args": {"items": "[x] read the report\n[x] read its title\n[>] fix the date <- 1, 2\n[ ] look again <- 3"}},
                {"content": "I found it.", "tool": "edit", "args": {"path": "report/dates.txt", "old": "11 May", "new": "12 May"}},
                {"tool": "tasks", "args": {"items": "[x] read the report\n[x] read its title\n[x] fix the date <- 1, 2\n[x] look again <- 3"}},
                {"content": LONG, "delay": 0.06, "timed": True},
                {"tool": "ask", "args": {"question": "Which of the two?", "options": ["the first", "the second"]}},
                {"content": "The first it is."},
                {"tool": "bash", "args": {"cmd": "make test"}},
                {"content": "Then I leave them."},
            ], model="example-7b", n_ctx=32768)
            server.model_path = str(d / "example.gguf")
            server.start()
            self.addCleanup(server.stop)
            (d / "config/nox").mkdir(parents=True)
            (d / "config/nox/nox.ini").write_text(f"[General]\nserver={server.url}\nworkspace={work}\n")
            env = {k: v for k, v in os.environ.items() if not k.startswith(("ZORIA_", "REVISH_", "ZAIAC_", "NOX_", "OLLAMA_"))}
            env.update(HOME=str(d), XDG_CONFIG_HOME=str(d / "config"), XDG_STATE_HOME=str(d / "state"), XDG_DATA_HOME=str(d / "data"), XDG_RUNTIME_DIR=str(d), QT_QPA_PLATFORM="offscreen",
                       NOX_TEST_WORK=str(work), NOX_TEST_SERVER=server.url, ZORIA_NOX_ONLY_SERVER="1", NOX_ENGINE=os.environ.get("NOX_BIN", str(ROOT / "bin/nox")), DBUS_SESSION_BUS_ADDRESS="unix:path=/nonexistent",
                       PATH=f"{ROOT / 'tests/bin'}:{os.environ['PATH']}", MIC=str(d / "mic"), HEARD=str(d / "heard"))      # never the real microphone
            (d / "data/whisper").mkdir(parents=True)
            (d / "data/whisper/ggml-large-v3-turbo-q5_0.bin").write_bytes(b"x")
            if "NOX_THEME" in os.environ:                                    # a look to take the pictures in
                (d / "state/zoria").mkdir(parents=True)
                (d / "state/zoria/app-theme.json").write_text(Path(os.environ["NOX_THEME"]).read_text())
            if "NOX_PICTURES" in os.environ:
                env["NOX_PICTURES"] = os.environ["NOX_PICTURES"]
            exe = os.environ.get("NOX_WINDOW_TEST") or subprocess.run(["sh", ROOT / "build.sh", d / "b"], env={**os.environ, "MAIN": "tests/window.cpp", "CXXFLAGS": "-O0"}, capture_output=True, text=True, check=True).stdout.split()[-1]
            r = subprocess.run([exe], env=env, capture_output=True, text=True, timeout=150)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr[-3000:])
            self.assertTrue(server.requests[0]["return_progress"])


class ModelFile(unittest.TestCase):
    """What the engine says a model is made of, from its file's header or from Ollama."""

    def shape(self, **kw):
        ollama = kw.pop("ollama", None)
        with tempfile.TemporaryDirectory() as d:
            f = Path(d) / "m.gguf"
            gguf(f, **kw)
            server = MockLlama([], ollama=["m"] if ollama else None)
            if ollama:
                server.show = {"modelfile": f"# x\nFROM {f}\nTEMPLATE x"} if ollama == "file" else ollama
            else:
                server.model_path = str(f)
            server.start()
            self.addCleanup(server.stop)
            p = subprocess.run([os.environ.get("NOX_BIN", str(ROOT / "bin/nox")), "--server", server.url, "--workspace", d], input="", capture_output=True, text=True, timeout=30)
            e = [json.loads(x) for x in p.stdout.splitlines()]
            return next(x for x in e if x["ev"] == "shape")

    def test_a_whole_file(self):
        s = self.shape()
        self.assertEqual((s["layers"], s["width"], s["heads"], s["kv"], s["quant"], s["ctx"]), (28, 3584, 28, 4, "Q4_K_M", 32768))
        self.assertEqual([(m["n"], m["in"], m["out"]) for m in s["mats"]], [("Q", 3584, 3584), ("K", 3584, 512), ("V", 3584, 512), ("O", 3584, 3584), ("gate", 3584, 18944), ("up", 3584, 18944), ("down", 18944, 3584)])
        self.assertEqual(s["mults"], 28 * (2 * 3584 * 3584 + 2 * 3584 * 512 + 3 * 3584 * 18944) + 3584 * 152064)

    def test_attention_over_the_context(self):
        s = self.shape()
        self.assertEqual((s["attn"], s["attnWindow"], s["loops"]), (28 * 28 * (128 + 128), 0, 1))

    def of(self, arch, values, tensors):
        with tempfile.TemporaryDirectory() as d:
            gguf_of(Path(d) / "m.gguf", arch, values, tensors)
            server = MockLlama([])
            server.model_path = str(Path(d) / "m.gguf")
            server.start()
            self.addCleanup(server.stop)
            p = subprocess.run([os.environ.get("NOX_BIN", str(ROOT / "bin/nox")), "--server", server.url, "--workspace", d], input="", capture_output=True, text=True, timeout=30)
            return next(x for x in map(json.loads, p.stdout.splitlines()) if x["ev"] == "shape")

    def test_a_looped_hybrid_model(self):
        # Dory 2.0's way, small: blocks 0-1 come in, 2-5 run `num_loops` times, 6-7 go out; a block with recurrent state
        # (ssm_*) mixes, the next one is the feed-forward half; block 1 is plain attention
        w, ff = 64, 256
        mix = lambda b: [(f"blk.{b}.attn_q.weight", w, 16), (f"blk.{b}.attn_k.weight", w, 32), (f"blk.{b}.attn_v.weight", w, 96), (f"blk.{b}.ssm_out.weight", w, w)]
        att = lambda b: [(f"blk.{b}.attn_q.weight", w, w), (f"blk.{b}.attn_k.weight", w, 32), (f"blk.{b}.attn_v.weight", w, 32), (f"blk.{b}.attn_output.weight", w, w)]
        ffn = lambda b: [(f"blk.{b}.ffn_up.weight", w, ff), (f"blk.{b}.ffn_down.weight", ff, w)]
        t = [("token_embd.weight", w, 1000), ("output.weight", w, 1000)] + mix(0) + att(1)
        for b in range(2, 8): t += mix(b) if b % 2 == 0 else ffn(b)
        size = lambda blocks: sum(x[1] * x[2] for x in t if any(x[0].startswith(f"blk.{b}.") for b in blocks))
        s = self.of("dory2", {"block_count": 8, "embedding_length": w, "attention.head_count": 4, "attention.head_count_kv": 2, "attention.key_length": 16,
                              "attention.value_length": 16, "num_loops": 3, "input_layer_count": 2, "recurrent_layer_count": 4}, t)
        self.assertEqual((s["loops"], s["loopFrom"], s["loopTo"]), (3, 2, 6))
        self.assertEqual(s["loopMults"], size(range(2, 6)))
        self.assertEqual(s["mults"], size([0, 1, 6, 7]) + 3 * size(range(2, 6)) + w * 1000)
        self.assertEqual([m["n"] for m in s["mats"]], ["Q", "K", "V", "O", "up", "down"])       # a mixing block and its feed-forward one
        self.assertEqual(s["attn"], 4 * 32)                                                    # only block 1 looks back over the context

    def test_loops_and_a_window(self):
        # Inkling's way: loop.start..loop.end run loop.count times, most layers see the last tokens only
        w = 32
        t = [("token_embd.weight", w, 100)]
        for b in range(6): t += [(f"blk.{b}.attn_q.weight", w, w), (f"blk.{b}.attn_k.weight", w, w), (f"blk.{b}.ffn_down_exps.weight", 64, w, 8)]
        s = self.of("inkling2_loop", {"block_count": 6, "embedding_length": w, "attention.head_count": 2, "expert_count": 8, "expert_used_count": 2,
                                      "loop.count": 3, "loop.start": 2, "loop.end": 4, "attention.sliding_window": 1024,
                                      "attention.sliding_window_pattern": [1, 1, 0, 1, 1, 0]}, t)
        block = 2 * w * w + 64 * w * 2
        self.assertEqual(s["mults"], 4 * block + 3 * 2 * block + w * 100)
        self.assertEqual((s["window"], s["attn"], s["attnWindow"]), (1024, 2 * 32 * (3 + 1), 2 * 32 * (1 + 1 + 3 + 1)))

    def test_the_word_table_counts_once(self):
        self.assertEqual(self.shape()["mults"], self.shape(output=False)["mults"])

    def test_a_broken_file_is_not_guessed_at(self):
        for cut in (3, 30, 200, 5000, 14000, 20000):
            self.assertEqual(self.shape(cut=cut), {"ev": "shape"}, cut)

    def test_ollama(self):
        self.assertEqual(self.shape(ollama="file")["layers"], 28)
        s = self.shape(ollama={"modelfile": "FROM /nonexistent", "details": {"quantization_level": "Q8_0"}, "model_info": {"general.architecture": "llama", "llama.block_count": 2, "llama.embedding_length": 64, "llama.attention.head_count": 4},
                               "tensors": [{"name": f"blk.{b}.{n}.weight", "shape": x} for b in (0, 1) for n, x in (("attn_q", [64, 64]), ("ffn_up", [64, 256]), ("ffn_down", [256, 64]))]})
        self.assertEqual(([m["n"] for m in s["mats"]], s["quant"], s["kv"]), (["Q", "up", "down"], "Q8_0", 4))
        self.assertEqual(self.shape(ollama={"model_info": {}}), {"ev": "shape"})


if __name__ == "__main__":
    unittest.main()
