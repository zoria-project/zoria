"""LACQUER's pictures of the sound (src/tap.hpp, src/viz.hpp) and its music from the web (src/web.hpp).

The pictures: the playing song read a second time beside mpv, at mpv's place in it; a 1 kHz tone must come out in the
band of 1 kHz, and after a seek into silence the reading must be silent too. Every picture draws, each its own way.

The web: yt-dlp is one of the test's own (LACQUER_YTDLP), answering from files; mpv's ytdl hook asks the same one, and
the sound it names is served from 127.0.0.1 by the test. Nothing reaches the network; nothing plays into a sound card."""
import functools
import http.server
import json
import os
import shutil
import subprocess
import tempfile
import threading
import unittest
from pathlib import Path

from test_lacquer import MUSIC, build

FAKE = r'''#!/usr/bin/env python3
# a yt-dlp that answers from files (LACQUER's tests): every call is written down
import json, os, shutil, sys
a = sys.argv[1:]
here = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(here, "calls.log"), "a") as f:
    f.write(json.dumps(a) + "\n")
url = a[a.index("--") + 1] if "--" in a else a[-1]
song = os.path.join(here, "tone.flac")
entries = [{"_type": "url", "ie_key": "Youtube", "id": "aaa", "url": "https://www.youtube.com/watch?v=aaa", "title": "Night Drive",
            "uploader": "Neon Parallax", "duration": 312, "thumbnails": [{"url": "https://i.example.test/aaa.jpg"}]},
           {"_type": "url", "ie_key": "Bandcamp", "url": "https://band.example.test/track/blue", "title": "Blue in the Small Hours",
            "uploader": "Abel Ruiz Quartet", "duration": 432}]
if "--dump-single-json" in a:
    if "list=" in url:
        print(json.dumps({"_type": "playlist", "id": "PL1", "title": "Night Set", "webpage_url": url, "extractor_key": "YoutubeTab", "entries": entries}))
    elif url.startswith("ytsearch"):
        print(json.dumps({"_type": "playlist", "id": url, "title": url, "extractor_key": "YoutubeSearch", "entries": entries}))
    else:
        print(json.dumps({"id": "aaa", "title": "Night Drive", "webpage_url": url, "uploader": "Neon Parallax", "duration": 312, "extractor_key": "Youtube"}))
elif "-J" in a:
    print(json.dumps({"id": "aaa", "title": "Night Drive", "webpage_url": url, "url": os.environ["FAKE_SOUND_URL"], "duration": 8,
                      "extractor": "youtube", "acodec": "flac", "vcodec": "none"}))
elif "-x" in a:
    folder, fmt = a[a.index("-P") + 1], a[a.index("--audio-format") + 1]
    names = ["Neon Parallax/Night Drive"] if "--no-playlist" in a else ["Night Set/01 Night Drive", "Night Set/02 Blue in the Small Hours"]
    for n in names:
        out = os.path.join(folder, n + "." + fmt)
        os.makedirs(os.path.dirname(out), exist_ok=True)
        shutil.copy(song, out)
        print("lacquer-progress 100.0%", flush=True)
        print(out, flush=True)
else:
    sys.exit(2)
'''


class Quiet(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


@unittest.skipUnless(shutil.which("ffmpeg"), "ffmpeg is not installed")
class PicturesAndWeb(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        built = build()
        if built.returncode != 0 or not MUSIC.exists():
            raise unittest.SkipTest("lacquer cannot be built here: " + built.stderr[-200:])
        cls.tmp = tempfile.TemporaryDirectory()
        t = Path(cls.tmp.name)
        # a 1 kHz tone for five seconds, then five of silence
        subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "sine=frequency=1000:duration=10", "-af", "volume=enable='gte(t,5)':volume=0",
                        "-metadata", "title=Tone", "-metadata", "artist=Test", "-y", str(t / "tone.flac")], check=True)
        (t / "yt-dlp").write_text(FAKE)
        (t / "yt-dlp").chmod(0o755)
        cls.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), functools.partial(Quiet, directory=str(t)))
        threading.Thread(target=cls.server.serve_forever, daemon=True).start()

    @classmethod
    def tearDownClass(cls):
        cls.server.shutdown()
        cls.server.server_close()
        cls.tmp.cleanup()

    def setUp(self):
        self.home = tempfile.TemporaryDirectory()
        h, t = self.home.name, self.tmp.name
        os.chmod(h, 0o700)
        self.env = {"HOME": h, "XDG_CACHE_HOME": h + "/cache", "XDG_STATE_HOME": h + "/state", "XDG_DATA_HOME": h + "/data", "XDG_CONFIG_HOME": h + "/config",
                    "XDG_RUNTIME_DIR": h, "PATH": os.environ["PATH"], "QT_QPA_PLATFORM": "offscreen", "LACQUER_AO": "null",
                    "LACQUER_YTDLP": t + "/yt-dlp", "FAKE_SOUND_URL": f"http://127.0.0.1:{self.server.server_address[1]}/tone.flac"}
        log = Path(t) / "calls.log"
        if log.exists():
            log.unlink()

    def tearDown(self):
        self.home.cleanup()

    def run_music(self, *args, timeout=60):
        r = subprocess.run([str(MUSIC), *map(str, args)], env=self.env, capture_output=True, text=True, timeout=timeout)
        self.assertEqual(r.returncode, 0, r.stderr)
        return r.stdout

    def calls(self):
        return [json.loads(l) for l in (Path(self.tmp.name) / "calls.log").read_text().splitlines()]

    # ---- the pictures
    def test_the_second_reading_hears_what_mpv_plays_where_it_plays_it(self):
        seen = json.loads(self.run_music("--viz-check", Path(self.tmp.name) / "tone.flac", 6.5))["seen"]
        playing, after = seen
        self.assertTrue(playing["got"], seen)
        self.assertTrue(800 < playing["hz"] < 1250, seen)                   # the tone's band
        self.assertGreater(playing["rms"], 0.05, seen)
        self.assertTrue(after["got"] and after["place"] > 6, seen)           # it followed the seek
        self.assertLess(after["rms"], 0.001, seen)                          # into the silence

    def test_every_picture_draws_its_own_way(self):
        lib = Path(self.home.name) / "lib/Test/Album"
        lib.mkdir(parents=True)
        for n in (1, 2):
            subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", f"sine=frequency={300 * n}:duration=20", "-metadata", f"title=Song {n}",
                            "-metadata", "artist=Test", "-metadata", "album=Album", "-metadata", f"track={n}", "-y", str(lib / f"0{n}.flac")], check=True)
        from PIL import Image
        pictures = {}
        for mode in ("bars", "mirror", "scope", "curve", "waterfall", "horizon", "binary", "field"):
            shot = Path(self.home.name) / f"{mode}.png"
            self.run_music("--shot-as", f"now:{mode}", shot, lib.parent.parent)
            im = Image.open(shot).convert("RGB")
            # the picture fills "now playing": between the words (which change by themselves) and the queue at the right
            pictures[mode] = im.crop((470, 30, im.width - 420, im.height - 100)).tobytes()
            self.assertGreater(len(set(im.crop((470, 30, im.width - 420, im.height - 100)).get_flattened_data())), 2, mode)
        self.assertEqual(len(set(pictures.values())), 8)                    # seven different pictures, and the field
        cfg = json.loads((Path(self.home.name) / "config/lacquer/config.json").read_text()) if (Path(self.home.name) / "config/lacquer/config.json").exists() else {}
        self.assertNotIn("stage", cfg)
        self.assertNotIn("visual", cfg)                                     # a picture shown for a test is not a choice kept

    def test_an_album_chosen_gets_its_head(self):
        lib = Path(self.home.name) / "lib/Test/Album"
        lib.mkdir(parents=True)
        subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "sine=frequency=300:duration=5", "-metadata", "title=Song", "-metadata", "artist=Test",
                        "-metadata", "album=Album", "-y", str(lib / "01.flac")], check=True)
        subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "color=c=0x2f8a9c:s=200x200", "-frames:v", "1", "-y", str(lib / "cover.png")], check=True)
        from PIL import Image
        plain, chosen = Path(self.home.name) / "plain.png", Path(self.home.name) / "chosen.png"
        self.run_music("--shot-as", "songs", plain, lib.parent.parent)
        self.run_music("--shot-as", "album:Album", chosen, lib.parent.parent)
        a, b = Image.open(plain).convert("RGB"), Image.open(chosen).convert("RGB")
        # the head's ground takes the cover's colour (more blue than red), where the plain window has the songs' list
        r, g, bl = b.getpixel((700, 100))
        self.assertGreater(bl, r + 15, (r, g, bl))
        self.assertNotEqual(a.getpixel((700, 100)), b.getpixel((700, 100)))

    # ---- the web
    def test_a_search_finds_and_names_what_plays(self):
        got = json.loads(self.run_music("--web", "search", "night drive"))
        self.assertFalse(got["playlist"])
        self.assertEqual([(f["title"], f["by"], f["stream"]) for f in got["found"]],
                         [("Night Drive", "Neon Parallax", "ytdl://https://www.youtube.com/watch?v=aaa"),
                          ("Blue in the Small Hours", "Abel Ruiz Quartet", "ytdl://https://band.example.test/track/blue")])
        self.assertEqual(self.calls()[-1][-2:], ["--", "ytsearch12:night drive"])          # a search, never a link guessed

    def test_a_link_to_a_playlist_is_a_playlist(self):
        got = json.loads(self.run_music("--web", "search", "https://www.youtube.com/playlist?list=PL1"))
        self.assertEqual((got["playlist"], got["title"], got["count"]), (True, "Night Set", 2))
        self.assertIn("--flat-playlist", self.calls()[-1])                  # its songs listed, not each one opened

    def test_saved_songs_land_in_the_library_folder_in_the_format_asked(self):
        lib = Path(self.home.name) / "Music/From the web"
        one = json.loads(self.run_music("--web", "save", "https://www.youtube.com/watch?v=aaa", lib, "m4a"))
        self.assertEqual(one["files"], [str(lib / "Neon Parallax/Night Drive.m4a")])
        call = self.calls()[-1]
        self.assertIn("--no-playlist", call)
        self.assertEqual(call[call.index("--audio-format") + 1], "m4a")
        self.assertIn("--embed-metadata", call)
        many = json.loads(self.run_music("--web", "list", "https://www.youtube.com/playlist?list=PL1", lib))
        self.assertEqual(len(many["files"]), 2)
        self.assertTrue(all(Path(f).exists() and "/Night Set/" in f for f in many["files"]))
        self.assertNotIn("--no-playlist", self.calls()[-1])

    def test_a_web_song_plays_through_yt_dlp_and_its_sound_is_read_for_the_pictures(self):
        got = json.loads(self.run_music("--play-check", "ytdl://https://www.youtube.com/watch?v=aaa"))
        self.assertTrue(got["playing"], got)
        self.assertEqual(got["opened"], self.env["FAKE_SOUND_URL"])         # what the pictures read
        self.assertEqual(got["error"], "")
        hook = [c for c in self.calls() if "-J" in c]
        self.assertTrue(hook and hook[-1][-1] == "https://www.youtube.com/watch?v=aaa", self.calls())
        self.assertIn("bestaudio/best", hook[-1])

    def test_a_radio_stream_is_not_handed_to_yt_dlp(self):
        # an address that is no web page: played as it is, yt-dlp not asked (it would only be asked if that failed)
        self.run_music("--play-check", self.env["FAKE_SOUND_URL"])
        self.assertFalse((Path(self.tmp.name) / "calls.log").exists() and self.calls(), "yt-dlp was asked")


if __name__ == "__main__":
    unittest.main()
