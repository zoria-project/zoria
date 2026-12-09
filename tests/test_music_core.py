"""The music player's core (tools/apps/music_core.hpp, through bin/revish-music): the library read from tags, ratings and
plays, playlists, automatic playlists and the equaliser's profiles. Sound files are made here with ffmpeg; every
folder is temporary, nothing of the user's music or settings is read or written."""
import json
import os
import shutil
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MUSIC = ROOT / "bin/revish-music"


@unittest.skipUnless(shutil.which("ffmpeg"), "ffmpeg is not installed")
class Core(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        built = subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "music"], capture_output=True, text=True)
        if built.returncode != 0 or not MUSIC.exists():
            raise unittest.SkipTest("revish-music cannot be built here: " + built.stderr[-200:])
        cls.tmp = tempfile.TemporaryDirectory()
        cls.lib = Path(cls.tmp.name) / "library"

        def song(rel, **tags):
            f = cls.lib / rel
            f.parent.mkdir(parents=True, exist_ok=True)
            meta = [x for k, v in tags.items() for x in ("-metadata", f"{k}={v}")]
            subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "sine=frequency=440:duration=2", *meta, "-y", str(f)], check=True)
            return str(f)

        cls.frost = song("Mist/Frost/01 First.flac", title="First frost", artist="Mist", album="Frost", genre="Ambient", track="1/3", date="2021")
        cls.glass = song("Mist/Frost/02 Glass.flac", title="Glass on puddles", artist="Mist", album="Frost", genre="Ambient", track="2/3", date="2021")
        cls.tram = song("Trio/Lanterns/tram.ogg", title="Tram at five", artist="Winter Trio", album="Lanterns", genre="Jazz", track="1", date="2019")
        cls.bare = song("Loose/03 - untagged.mp3")
        cls.va1 = song("Mix/Sampler/a.flac", title="A", artist="One", album="Sampler")
        cls.va2 = song("Mix/Sampler/b.flac", title="B", artist="Two", album="Sampler")
        (cls.lib / "Mist/Frost/cover.jpg").write_bytes(b"not music")

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def setUp(self):
        self.home = tempfile.TemporaryDirectory()
        h = self.home.name
        self.env = {"HOME": h, "XDG_CACHE_HOME": h + "/cache", "XDG_STATE_HOME": h + "/state", "XDG_DATA_HOME": h + "/data", "XDG_CONFIG_HOME": h + "/config",
                    "PATH": os.environ["PATH"]}

    def tearDown(self):
        self.home.cleanup()

    def run_(self, *args):
        return subprocess.run([str(MUSIC), *args], env=self.env, capture_output=True, text=True, timeout=120)

    def out(self, *args):
        r = self.run_(*args)
        self.assertEqual(r.returncode, 0, r.stderr)
        return json.loads(r.stdout) if r.stdout.strip().startswith(("{", "[")) else r.stdout.strip()

    def test_the_library_is_what_the_tags_say(self):
        self.assertEqual(self.out("--scan", str(self.lib)), {"tracks": 6, "artists": 4, "albums": 4, "genres": 3, "seconds": 12})
        tracks = {t["title"]: t for t in self.out("--tracks", str(self.lib))}
        glass = tracks["Glass on puddles"]
        self.assertEqual((glass["artist"], glass["album"], glass["genre"], glass["track"], glass["year"]), ("Mist", "Frost", "Ambient", 2, "2021"))
        self.assertAlmostEqual(glass["length"], 2.0, delta=0.2)
        bare = tracks["03 - untagged"]
        self.assertEqual((bare["artist"], bare["album"], bare["track"], bare["genre"]), ("library", "Loose", 3, "Unknown"))   # the folders and the file name stand in
        self.assertEqual({tracks["A"]["artist"], tracks["B"]["artist"]}, {"Various Artists"})        # one album of several artists
        order = [t["title"] for t in self.out("--tracks", str(self.lib)) if t["artist"] == "Mist"]
        self.assertEqual(order, ["First frost", "Glass on puddles"])                              # an album in its own order

    def test_the_cache_is_used_until_a_file_changes(self):
        self.out("--scan", str(self.lib))
        cache = Path(self.home.name) / "cache/revish-music/library.json"
        db = json.loads(cache.read_text())
        db[self.tram]["title"] = "from the cache"
        cache.write_text(json.dumps(db))
        self.assertIn("from the cache", [t["title"] for t in self.out("--tracks", str(self.lib))])
        os.utime(self.tram, (time.time() + 5, time.time() + 5))
        self.assertIn("Tram at five", [t["title"] for t in self.out("--tracks", str(self.lib))])   # read again once it changed

    def test_ratings_and_plays(self):
        self.assertEqual(self.out("--stats", self.glass), {"rating": 0, "plays": 0, "last": 0})
        self.assertEqual(self.out("--rate", self.glass, "5")["rating"], 5)
        self.out("--played", self.glass)
        s = self.out("--played", self.glass)
        self.assertEqual((s["rating"], s["plays"]), (5, 2))
        self.assertGreater(s["last"], time.time() - 60)
        self.assertNotEqual(self.run_("--rate", self.glass, "9").returncode, 0)

    def test_playlists_are_plain_m3u_and_are_never_deleted(self):
        self.out("--playlist", "add", "Night drive", self.glass, self.tram)
        self.out("--playlist", "add", "Night drive", self.frost)
        self.assertEqual(self.out("--playlist", "show", "Night drive"), [self.glass, self.tram, self.frost])
        f = Path(self.home.name) / "data/revish-music/playlists/Night drive.m3u8"
        self.assertEqual(f.read_text(), "#EXTM3U\n" + "\n".join([self.glass, self.tram, self.frost]) + "\n")
        self.assertEqual(self.out("--playlist", "list"), ["Night drive"])
        self.out("--playlist", "add", "../../escape", self.glass)                 # a name is a name, never a path
        self.assertFalse((Path(self.home.name) / "data/escape.m3u8").exists())
        self.assertTrue(all(p.parent.name == "playlists" for p in Path(self.home.name).rglob("*.m3u8")))
        self.out("--playlist", "remove", "Night drive")
        self.assertFalse(f.exists())
        self.assertTrue(Path(str(f) + ".removed").exists())                       # put aside, not deleted

    def test_automatic_playlists_follow_their_rule(self):
        names = [a["name"] for a in self.out("--auto", "list")]
        self.assertEqual(names, ["Top rated", "Recently added", "Recently played", "Most played", "Never played"])
        self.assertEqual(self.out("--auto", "show", "Top rated", str(self.lib)), [])
        self.out("--rate", self.glass, "5")
        self.out("--rate", self.tram, "4")
        self.out("--rate", self.frost, "3")
        self.assertEqual([t["title"] for t in self.out("--auto", "show", "Top rated", str(self.lib))], ["Glass on puddles", "Tram at five"])   # best first
        self.out("--played", self.tram)
        self.assertEqual([t["title"] for t in self.out("--auto", "show", "Recently played", str(self.lib))], ["Tram at five"])
        never = [t["title"] for t in self.out("--auto", "show", "Never played", str(self.lib))]
        self.assertEqual(len(never), 5)
        self.assertNotIn("Tram at five", never)
        self.assertEqual(len(self.out("--auto", "show", "Recently added", str(self.lib))), 6)

    def test_the_equaliser_has_profiles_and_keeps_yours(self):
        profiles = {p["name"]: p for p in self.out("--eq", "list")}
        self.assertTrue({"Flat", "Headphones", "Bass", "Vocal", "Night"} <= set(profiles))
        self.assertTrue(all(len(p["gain"]) == 10 for p in profiles.values()))
        self.assertEqual(self.out("--eq", "af", "Flat"), "")                      # flat is no filter at all
        bass = self.out("--eq", "af", "Bass")
        self.assertTrue(bass.startswith("lavfi=[volume=-7.0dB,equalizer=f=31:t=o:w=1:g=7.0,"), bass)   # the level comes down by the largest boost
        self.assertNotIn("f=16000", bass)                                         # a band left alone gets no filter
        self.out("--eq", "save", "My desk", "2", "1", "0", "0", "-1", "0", "0", "1", "2", "30")
        mine = {p["name"]: p for p in self.out("--eq", "list")}["My desk"]
        self.assertEqual((mine["gain"][0], mine["gain"][9], mine["builtin"]), (2, 12, False))        # held to ±12 dB
        self.out("--eq", "use", "My desk")
        self.assertTrue({p["name"]: p for p in self.out("--eq", "list")}["My desk"]["current"])
        self.assertNotEqual(self.run_("--eq", "save", "Bass", *["0"] * 10).returncode, 0)            # a built-in one is not overwritten
        self.assertNotEqual(self.run_("--eq", "forget", "Bass").returncode, 0)
        self.assertNotEqual(self.run_("--eq", "save", "Short", "1", "2").returncode, 0)
        self.out("--eq", "forget", "My desk")
        left = {p["name"]: p for p in self.out("--eq", "list")}
        self.assertNotIn("My desk", left)
        self.assertTrue(left["Flat"]["current"])

    def test_the_profiles_are_filters_ffmpeg_accepts(self):
        for name in ("Headphones", "Night", "Small speakers"):
            chain = self.out("--eq", "af", name)
            graph = chain[len("lavfi=["):-1]
            r = subprocess.run(["ffmpeg", "-v", "error", "-f", "lavfi", "-i", "sine=frequency=440:duration=0.3", "-af", graph, "-f", "null", "-"], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, name + ": " + r.stderr)


@unittest.skipUnless(shutil.which("ffmpeg"), "ffmpeg is not installed")
class Playing(unittest.TestCase):
    """The player itself: a moment of real playing (into no sound card: REVISH_MUSIC_AO=null), the window drawn offscreen,
    and the desktop's way in (MPRIS) on a session bus of the test's own."""
    @classmethod
    def setUpClass(cls):
        built = subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "music"], capture_output=True, text=True)
        if built.returncode != 0 or not MUSIC.exists():
            raise unittest.SkipTest("revish-music cannot be built here: " + built.stderr[-200:])
        cls.tmp = tempfile.TemporaryDirectory()
        cls.lib = Path(cls.tmp.name) / "library"
        cls.songs = []
        for i, (title, freq) in enumerate((("One", 220), ("Two", 330), ("Three", 440)), 1):
            f = cls.lib / f"Band/Record/{i:02d}.flac"
            f.parent.mkdir(parents=True, exist_ok=True)
            subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", f"sine=frequency={freq}:duration=6", "-metadata", f"title={title}", "-metadata", "artist=Band",
                            "-metadata", "album=Record", "-metadata", "genre=Test", "-metadata", f"track={i}", "-y", str(f)], check=True)
            cls.songs.append(str(f))

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def setUp(self):
        self.home = tempfile.TemporaryDirectory()
        h = self.home.name
        self.env = {"HOME": h, "XDG_CACHE_HOME": h + "/cache", "XDG_STATE_HOME": h + "/state", "XDG_DATA_HOME": h + "/data", "XDG_CONFIG_HOME": h + "/config",
                    "XDG_RUNTIME_DIR": h, "PATH": os.environ["PATH"], "QT_QPA_PLATFORM": "offscreen", "REVISH_MUSIC_AO": "null"}

    def tearDown(self):
        self.home.cleanup()

    def test_it_plays_and_the_equaliser_is_in_the_chain(self):
        r = subprocess.run([str(MUSIC), "--play-check", self.songs[0], "Bass"], env=self.env, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        got = json.loads(r.stdout)
        self.assertTrue(got["playing"])
        self.assertGreater(got["position"], 0.5)                                  # time moves
        self.assertAlmostEqual(got["length"], 6, delta=0.3)
        self.assertGreater(got["level"], 0.1)                                     # the meter reads the real sound
        self.assertIn("equalizer=f=31:t=o:w=1:g=7.0", got["af"])
        self.assertIn("astats", got["af"])
        flat = json.loads(subprocess.run([str(MUSIC), "--play-check", self.songs[0], "Flat"], env=self.env, capture_output=True, text=True, timeout=60).stdout)
        self.assertNotIn("equalizer", flat["af"])                                 # flat adds nothing to the sound's path
        self.assertEqual(flat["profile"], "Flat")

    def test_the_window_draws(self):
        shot = Path(self.home.name) / "window.png"
        r = subprocess.run([str(MUSIC), "--shot", str(shot), str(self.lib)], env=self.env, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertGreater(shot.stat().st_size, 20000)

    @unittest.skipUnless(shutil.which("dbus-run-session") and shutil.which("gdbus"), "no private session bus to be had")
    def test_the_desktop_reaches_it(self):
        dest, obj = "org.mpris.MediaPlayer2.revish-music", "/org/mpris/MediaPlayer2"
        script = f'''
"{MUSIC}" "{self.songs[0]}" "{self.songs[1]}" >/dev/null 2>&1 &
pid=$!
for i in $(seq 40); do gdbus introspect --session --dest {dest} --object-path {obj} >/dev/null 2>&1 && break; sleep 0.25; done
sleep 1.2
get() {{ gdbus call --session --dest {dest} --object-path {obj} --method org.freedesktop.DBus.Properties.Get org.mpris.MediaPlayer2.Player "$1"; }}
echo "status1 $(get PlaybackStatus)"
echo "meta1 $(get Metadata)"
gdbus call --session --dest {dest} --object-path {obj} --method org.mpris.MediaPlayer2.Player.Pause >/dev/null; sleep 0.5
echo "status2 $(get PlaybackStatus)"
gdbus call --session --dest {dest} --object-path {obj} --method org.mpris.MediaPlayer2.Player.Next >/dev/null; sleep 1
echo "meta2 $(get Metadata)"
echo "status3 $(get PlaybackStatus)"
echo "identity $(gdbus call --session --dest {dest} --object-path {obj} --method org.freedesktop.DBus.Properties.Get org.mpris.MediaPlayer2 Identity)"
gdbus call --session --dest {dest} --object-path {obj} --method org.mpris.MediaPlayer2.Quit >/dev/null
for i in $(seq 20); do kill -0 $pid 2>/dev/null || break; sleep 0.25; done
kill -0 $pid 2>/dev/null && {{ echo "still running"; kill $pid; }}
exit 0
'''
        env = {k: v for k, v in self.env.items()}
        r = subprocess.run(["dbus-run-session", "--", "sh", "-c", script], env=env, capture_output=True, text=True, timeout=120)
        out = dict(line.split(" ", 1) for line in r.stdout.splitlines() if " " in line)
        self.assertIn("Playing", out.get("status1", ""), r.stdout + r.stderr)
        self.assertIn("'xesam:title': <'One'>", out.get("meta1", ""))
        self.assertIn("Band", out.get("meta1", ""))
        self.assertIn("Paused", out.get("status2", ""))
        self.assertIn("'xesam:title': <'Two'>", out.get("meta2", ""))                # Next went to the second song
        self.assertIn("Playing", out.get("status3", ""))
        self.assertIn("ReviSH music", out.get("identity", ""))
        self.assertNotIn("still running", r.stdout)                                # Quit ends it


if __name__ == "__main__":
    unittest.main()
