"""Speaking to NOX (voice.hpp) as a desktop uses it, nox --listen: a stand-in for the microphone and for whisper.cpp
(tests/bin). No real microphone is ever opened."""
import json
import os
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
NOX = os.environ.get("NOX_BIN") or str(HERE.parent / "bin/nox")


class Voice(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory(prefix="nox-voice-")
        self.addCleanup(t.cleanup)
        self.d = Path(t.name)
        self.models = self.d / "data/whisper"
        self.models.mkdir(parents=True)
        for n in ("ggml-base.bin", "ggml-large-v3-turbo-q5_0.bin", "ggml-silero-v5.bin"):
            (self.models / n).write_bytes(b"x")

    def listen(self, say="done\n", after=.7, setting="", **env):
        (self.d / "conf/nox").mkdir(parents=True, exist_ok=True)
        (self.d / "conf/nox/nox.ini").write_text(f"[General]\nserver=http://127.0.0.1:9\nvoiceModel={setting}\n")
        e = {**os.environ, "PATH": f"{HERE / 'bin'}:/usr/bin", "HOME": str(self.d), "XDG_CONFIG_HOME": str(self.d / "conf"), "XDG_DATA_HOME": str(self.d / "data"),
             "HEARD": str(self.d / "heard"), "DBUS_SESSION_BUS_ADDRESS": "disabled:", **env}
        p = subprocess.Popen([NOX, "--listen"], env=e, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        self.addCleanup(p.stdout.close)
        time.sleep(after)
        if p.poll() is None and say is not None:
            p.stdin.write(say)
        try:
            p.stdin.close()
        except BrokenPipeError:
            pass
        code = p.wait(15)
        heard = (self.d / "heard").read_text().splitlines() if (self.d / "heard").exists() else []
        return code, [json.loads(x) for x in p.stdout.read().splitlines()], [json.loads(x) for x in heard]

    def test_words(self):
        code, out, heard = self.listen(after=1.2)
        self.assertEqual((code, out[0], out[-1]), (0, {"listening": True}, {"text": "fix the title too."}))
        self.assertIn({"writing": True}, out)
        self.assertTrue(any(o.get("level", 0) > .5 for o in out))
        self.assertEqual(len(heard), 1)
        h = heard[0]
        self.assertEqual((h["riff"], h["rate"], h["says"]), ("RIFF", 16000, h["bytes"]))
        self.assertGreater(h["bytes"], 32000 * .6)
        self.assertTrue(h["args"][h["args"].index("-m") + 1].endswith("ggml-large-v3-turbo-q5_0.bin"))      # the best of the three
        self.assertEqual(list(self.d.rglob("*.wav")), [])            # the sound is nowhere on the disk

    def test_silence_never_reaches_the_model(self):
        code, out, heard = self.listen(MIC="quiet", after=1)
        self.assertEqual((code, heard), (1, []))
        self.assertIn("silence", out[-1]["error"])

    def test_thrown_away(self):
        for say in ("drop\n", None):                                  # told so, or whoever asked is gone
            code, out, heard = self.listen(say=say)
            self.assertEqual((code, heard), (0, []))
            self.assertFalse(any("text" in o or "writing" in o for o in out))

    def test_a_full_graphics_card(self):
        code, out, heard = self.listen(CARD="full")
        self.assertEqual((code, out[-1]["text"], len(heard)), (0, "fix the title too.", 2))
        self.assertIn("-ng", heard[1]["args"])

    def test_no_words(self):
        code, out, _ = self.listen(WORDS="[BLANK_AUDIO]")
        self.assertEqual((code, out[-1]), (1, {"error": "No words in it"}))

    def test_what_is_missing_is_said(self):
        self.assertIn("no target node", self.listen(MIC="broken")[1][-1]["error"])
        self.assertIn("settings is not there", self.listen(setting="/nowhere/ggml.bin")[1][-1]["error"])
        for f in self.models.iterdir():
            f.unlink()
        if not list(Path("/usr/share").glob("whisper*/ggml-*.bin")):
            self.assertIn("ggml-large-v3-turbo-q5_0.bin", self.listen()[1][-1]["error"])
        self.assertEqual(self.listen()[2], [])


if __name__ == "__main__":
    unittest.main()
