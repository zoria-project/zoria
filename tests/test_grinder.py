"""GRINDER (revish-helper grinder, tools/helper/grinder.cpp): loops, songs (sections, the song line, inheritance), ramps,
chords, stems, the panel's JSON, and the gapless stream (sent to a file through $GRINDER_PLAYER, never to a sound card)."""
import json
import os
import subprocess
import tempfile
import unittest
import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
HELPER = ROOT / "bin/revish-helper"
SR, TAIL = 44100, 0.6                                    # grinder.cpp's sample rate and the ring-out at a song's end
EUCLID_11_16 = "x.xx.xx.xx.xx.xx"                        # euclid(11,16), as the grid writes it


def bar_frames(bpm, steps=16):
    return int(60 / bpm / 4 * SR) * steps


LOOP = """bpm 240
steps 16
bars 4
seed 9
inst kick  kick  tune=52 bend=8 decay=0.16 drive=12 click=0.35
inst hat   hat   decay=0.035 tone=0.9
inst snare snare decay=0.12 tone=0.5 drive=3
inst bass  bass  wave=saw note=E1 decay=0.18 cutoff=700 drive=6
pat kick  x...x...x...x...
pat kick 4 xxxxxxxxxxxxxxxx
pat snare ....x.......x...
pat hat   euclid(11,16) gain=0.45
pat bass  x..x..x...x..... notes=E1,E1,G1,A1
fx kick   drive=4
fx master drive=1.6 limit=1 gain=0.92
"""

SONG = LOOP + """
section intro
mute kick snare
fx master lowpass=300>8000

section drop
pat snare 2 xxxxxxxxXXXXXXXX
unmute kick

section break
bars 2
solo snare

section outro
fx master gain=0.92>0

song intro drop x2 break outro
"""


def rms(x):
    return float(np.sqrt(np.mean(np.square(x)))) if len(x) else 0.0


def centroid(x):
    spec = np.abs(np.fft.rfft(x))
    return float((spec * np.fft.rfftfreq(len(x), 1 / SR)).sum() / max(1e-9, spec.sum()))


def frames(path):
    with wave.open(str(path)) as w:
        return w.readframes(w.getnframes())


def read(path):
    return np.frombuffer(frames(path), "<i2").astype(float).reshape(-1, 2)[:, 0] / 32767


class Grinder(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        subprocess.run(["sh", str(ROOT / "scripts/build-helper.sh"), "--if-stale"], check=True, capture_output=True)

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)
        self.n = 0

    def tearDown(self):
        self.tmp.cleanup()

    def script(self, text, name="t.gr"):
        p = self.dir / name
        p.write_text(text)
        return p

    def grinder(self, *args, env=None, feed=None, timeout=60):
        return subprocess.run([str(HELPER), "grinder", *map(str, args)], env=env, input=feed, capture_output=True, text=True,
                              timeout=timeout, check=True)

    def render(self, path, section=None):
        """The loop (or one section) once, without the ring-out; a song with its song line and the ring-out."""
        self.n += 1
        wav = self.dir / f"r{self.n}.wav"
        self.grinder("render", path, "-o", wav, *(["--section", section] if section is not None else []))
        return wav

    def grid(self, path):
        return json.loads(self.grinder("grid", path).stdout)

    @staticmethod
    def section(d, name):
        return {r["name"]: r for r in next(s for s in d["sections"] if s["name"] == name)["rows"]}

    # ---- loops
    def test_a_loop_is_four_bars_and_the_same_every_time(self):
        f = self.script(LOOP)
        a, b = frames(self.render(f)), frames(self.render(f))
        self.assertEqual(a, b)
        self.assertEqual(len(a) // 4, bar_frames(240) * 4)
        self.assertGreater(float(np.max(np.abs(read(self.render(f))))), 0.1)

    def test_muting_one_instrument_leaves_the_others_as_they_were(self):
        alone = self.grinder("stems", self.script(LOOP), "-o", self.dir / "a")
        muted = self.script(LOOP + "mute snare kick\n", "m.gr")
        again = self.grinder("stems", muted, "-o", self.dir / "b")
        self.assertTrue(alone.returncode == again.returncode == 0)
        self.assertEqual(frames(self.dir / "a/hat.wav"), frames(self.dir / "b/hat.wav"))
        main = self.section(self.grid(muted), "")
        self.assertFalse(main["kick"]["audible"])
        self.assertTrue(main["hat"]["audible"])

    def test_stems_add_up_to_the_mix(self):
        bare = LOOP.replace("fx master drive=1.6 limit=1 gain=0.92\n", "")            # the stems are taken before the master
        f = self.script(bare)
        self.grinder("stems", f, "-o", self.dir / "stems")
        paths = sorted((self.dir / "stems").glob("*.wav"))
        self.assertEqual([p.stem for p in paths], ["bass", "hat", "kick", "snare"])
        total = sum(read(p) for p in paths)
        self.assertLess(float(np.max(np.abs(total - read(self.render(f))))), 4 / 32767)

    def test_a_missing_sample_is_an_error_on_its_line_not_a_crash(self):
        f = self.script("inst amen sample path=/nope/break.wav\npat amen x...\nbogus 1\npat ghost x.x.\n")
        lines = {e["line"]: e["text"] for e in self.grid(f)["errors"]}
        self.assertIn("cannot read", lines[1])
        self.assertIn("unknown command", lines[3])
        self.assertIn("unknown instrument 'ghost'", lines[4])
        self.assertEqual(len(frames(self.render(f))) // 4, bar_frames(180) * 4)          # silence, the default length

    # ---- songs
    def test_the_song_line_orders_and_repeats_sections(self):
        f = self.script(SONG)
        self.assertEqual([o["name"] for o in self.grid(f)["song"]], ["intro", "drop", "drop", "break", "outro"])
        self.assertEqual(len(frames(self.render(f))) // 4, bar_frames(240) * 18 + int(SR * TAIL))   # the ring-out at the end
        out = self.dir / "out.raw"
        ticks = self.grinder("play", f, "--loops", "1", "--ticks", env=dict(os.environ, GRINDER_PLAYER=f"cat > {out}")).stdout
        bars = [l.split() for l in ticks.splitlines() if l.startswith("bar ")]
        self.assertEqual(len(bars), 4 + 4 + 4 + 2 + 4)
        self.assertEqual([b[6] for b in bars[::2]][:4], ["intro", "intro", "drop", "drop"])

    def test_without_a_song_line_the_sections_play_as_written(self):
        d = self.grid(self.script(SONG.replace("song intro drop x2 break outro", "")))
        self.assertEqual([o["name"] for o in d["song"]], ["intro", "drop", "break", "outro"])

    def test_sections_inherit_and_override(self):
        d = self.grid(self.script(SONG))
        intro, drop, brk = self.section(d, "intro"), self.section(d, "drop"), self.section(d, "break")
        self.assertFalse(intro["kick"]["audible"])
        self.assertTrue(drop["kick"]["audible"])                                     # unmute: back in the drop
        self.assertEqual(drop["snare"]["bars"][1]["pattern"], "xxxxxxxxXXXXXXXX")    # its own fill on bar 2
        self.assertEqual(drop["snare"]["bars"][0]["pattern"], "....x.......x...")    # the groundwork's base
        self.assertEqual(next(s for s in d["sections"] if s["name"] == "break")["bars"], 2)
        self.assertEqual((brk["snare"]["audible"], brk["hat"]["audible"]), (True, False))
        self.assertEqual((drop["snare"]["bars"][0]["local"], drop["snare"]["bars"][1]["local"]), (False, True))

    def test_ramps_open_the_filter_and_fade_out(self):
        f = self.script(SONG.replace("mute kick snare", ""))
        intro, outro, bar = read(self.render(f, "intro")), read(self.render(f, "outro")), bar_frames(240)
        self.assertGreater(centroid(intro[3 * bar:4 * bar]), 1.5 * centroid(intro[:bar]))
        self.assertLess(rms(outro[3 * bar:4 * bar]), 0.5 * rms(outro[:bar]))

    def test_unknown_sections_in_the_song_are_errors(self):
        d = self.grid(self.script(LOOP + "section a\nsong a nope x2\n"))
        self.assertTrue(any("no section of that name" in e["text"] for e in d["errors"]))
        self.assertTrue(any("repeats nothing" in e["text"] for e in self.grid(self.script("song x2\n", "r.gr"))["errors"]))
        self.assertEqual([o["name"] for o in d["song"]], ["a"])

    def test_a_chord_sounds_all_its_notes(self):
        x = read(self.render(self.script("bpm 120\nbars 1\ninst p tone wave=sine note=A3+E4 decay=0.6 cutoff=0 drive=0\npat p x...............\n")))[: SR // 2]
        spec = np.abs(np.fft.rfft(x))
        f = np.fft.rfftfreq(len(x), 1 / SR)
        top = sorted(f[np.argsort(spec)[-6:]])
        self.assertTrue(any(abs(v - 220) < 5 for v in top) and any(abs(v - 329.6) < 5 for v in top), top)

    def test_a_pad_holds_for_its_length(self):
        x = read(self.render(self.script("bpm 120\nsteps 16\nbars 1\ninst p pad note=C3+E3+G3 attack=0.05 release=0.2 cutoff=0\n"
                                         "pat p x............... len=8\n")))
        half = int(2.0 / 2 * SR)                                                     # len=8 of 16 steps at 120 bpm = 1 s
        self.assertGreater(rms(x[int(0.7 * SR):int(0.9 * SR)]), 0.5 * rms(x[int(0.2 * SR):int(0.4 * SR)]))
        self.assertLess(rms(x[half + int(0.6 * SR):half + int(0.8 * SR)]), 0.1 * rms(x[int(0.2 * SR):int(0.4 * SR)]))

    # ---- what the panel reads
    def test_grid_resolves_every_bar_of_every_section(self):
        d = self.grid(self.script(SONG))
        self.assertEqual([s["name"] for s in d["sections"]], ["", "intro", "drop", "break", "outro"])
        self.assertEqual([o["name"] for o in d["song"]], ["intro", "drop", "drop", "break", "outro"])
        main = {r["name"]: r for r in d["sections"][0]["rows"]}
        self.assertEqual(main["hat"]["bars"][0]["pattern"], EUCLID_11_16)
        self.assertTrue(main["hat"]["bars"][0]["computed"])
        self.assertEqual(main["kick"]["bars"][3], {"pattern": "x" * 16, "line": 10, "own": True, "local": True, "computed": False})
        drop = {r["name"]: r for r in d["sections"][2]["rows"]}
        self.assertEqual((drop["snare"]["bars"][1]["own"], drop["snare"]["bars"][1]["local"]), (True, True))
        self.assertEqual((drop["snare"]["bars"][0]["line"], drop["snare"]["bars"][0]["local"]), (11, False))
        self.assertTrue(drop["kick"]["unmutedHere"])
        self.assertEqual(d["sections"][3]["bars"], 2)
        self.assertTrue(d["isSong"])
        self.assertEqual(d["errors"], [])

    # ---- playback
    def stream(self, *args, feed=None, timeout=30):
        out = self.dir / "out.raw"
        p = self.grinder(*args, env=dict(os.environ, GRINDER_PLAYER=f"cat > {out}"), feed=feed, timeout=timeout)
        return out.read_bytes(), p.stdout

    def test_the_stream_is_the_loop_without_a_gap(self):
        f = self.script(LOOP.replace("bpm 240", "bpm 480"))
        raw, out = self.stream("play", f, "--loops", "2", "--ticks")
        one = frames(self.render(f))
        self.assertEqual(raw, one + one)
        ticks = [l.split() for l in out.splitlines() if l.startswith("bar ")]
        self.assertEqual([t[1] for t in ticks], ["1", "2", "3", "4"] * 2)
        self.assertEqual({t[6] for t in ticks}, {"main"})

    def test_a_section_loops_on_its_own(self):
        f = self.script(SONG.replace("bpm 240", "bpm 600"))
        raw, out = self.stream("play", f, "--section", "break", "--loops", "1", "--ticks")
        self.assertEqual(raw, frames(self.render(f, "break")))
        self.assertEqual([l.split()[6] for l in out.splitlines() if l.startswith("bar ")], ["break", "break"])

    def test_render_writes_the_whole_song(self):
        wav = self.render(self.script(SONG))
        with wave.open(str(wav)) as w:
            seconds = w.getnframes() / w.getframerate()
        self.assertAlmostEqual(seconds, 18 * bar_frames(240) / SR + TAIL, places=2)


if __name__ == "__main__":
    unittest.main()
