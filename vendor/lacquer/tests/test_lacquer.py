"""LACQUER's core (src/core.hpp, through the program): the library read from tags, ratings and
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
# the program under test: this project's own build, or the one a caller names (ReviSH tests the copy it ships)
MUSIC = Path(os.environ.get("LACQUER_BIN") or ROOT / "bin/lacquer")


def build():
    if os.environ.get("LACQUER_BIN"):
        return subprocess.CompletedProcess([], 0, "", "")
    return subprocess.run(["sh", str(ROOT / "build.sh")], capture_output=True, text=True)


@unittest.skipUnless(shutil.which("ffmpeg"), "ffmpeg is not installed")
class Core(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        built = build()
        if built.returncode != 0 or not MUSIC.exists():
            raise unittest.SkipTest("lacquer cannot be built here: " + built.stderr[-200:])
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

    def test_the_same_folder_twice_shows_its_albums_once(self):
        # the user's library had ~/Music and the same folder through a link to home: every album twice
        link = Path(self.home.name) / "elsewhere"
        link.symlink_to(self.lib)
        whole = {"tracks": 6, "artists": 4, "albums": 4, "genres": 3, "seconds": 12}
        self.assertEqual(self.out("--scan", str(self.lib), str(link)), whole)
        self.assertEqual(self.out("--scan", str(self.lib), str(self.lib / "Mist"), str(self.lib) + "/"), whole)
        self.assertEqual(self.out("--scan", str(link), str(self.lib)), whole)

    def test_a_folder_already_read_is_not_added_again(self):
        link = Path(self.home.name) / "via-link"
        link.symlink_to(self.lib)
        other = Path(self.home.name) / "other"
        other.mkdir()
        covered = lambda folder, *roots: self.run_("--covered", str(folder), *map(str, roots)).stdout.strip()
        self.assertEqual(covered(link, self.lib), "true")                      # the same folder through a link
        self.assertEqual(covered(self.lib / "Mist/Frost", self.lib), "true")   # a folder inside it
        self.assertEqual(covered(self.lib, link), "true")
        self.assertEqual(covered(other, self.lib), "false")
        self.assertEqual(covered(self.lib, self.lib / "Mist"), "false")        # a larger one is new (it takes the smaller's place)

    def test_the_cache_is_used_until_a_file_changes(self):
        self.out("--scan", str(self.lib))
        cache = Path(self.home.name) / "cache/lacquer/library.json"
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
        f = Path(self.home.name) / "data/lacquer/playlists/Night drive.m3u8"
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
class Sources(unittest.TestCase):
    """Radio stations, podcast feeds and writing tags: files and folders of the test's own, and no network (a feed is
    read from a file)."""
    @classmethod
    def setUpClass(cls):
        built = build()
        if built.returncode != 0 or not MUSIC.exists():
            raise unittest.SkipTest("lacquer cannot be built here: " + built.stderr[-200:])

    def setUp(self):
        self.home = tempfile.TemporaryDirectory()
        h = self.home.name
        self.env = {"HOME": h, "XDG_CACHE_HOME": h + "/cache", "XDG_STATE_HOME": h + "/state", "XDG_DATA_HOME": h + "/data", "XDG_CONFIG_HOME": h + "/config",
                    "PATH": os.environ["PATH"]}

    def tearDown(self):
        self.home.cleanup()

    def run_(self, *args):
        return subprocess.run([str(MUSIC), *args], env=self.env, capture_output=True, text=True, timeout=120)

    def test_the_stations_that_come_along_are_offered_once(self):
        shipped = json.loads(self.run_("--station", "shipped").stdout)
        self.assertGreaterEqual(len(shipped), 5)
        self.assertTrue(all(s["url"].startswith(("http://", "https://")) and "FLAC" in s["name"] for s in shipped), shipped)
        self.assertGreaterEqual(sum("jazz" in s["name"].lower() for s in shipped), 2)
        self.assertEqual(json.loads(self.run_("--station", "list").stdout), shipped)              # a new user's list
        gone = shipped[0]["url"]
        self.assertEqual(self.run_("--station", "remove", gone).returncode, 0)
        self.run_("--station", "add", "Mine", "https://radio.example/mine")
        got = json.loads(self.run_("--station", "list").stdout)                                   # removed stays removed; theirs is kept
        self.assertEqual([s["url"] for s in got], [s["url"] for s in shipped[1:]] + ["https://radio.example/mine"])

    @unittest.skipUnless(os.environ.get("LACQUER_NET") == "1", "plays real stations from the network: LACQUER_NET=1")
    def test_every_station_that_comes_along_plays_and_sends_flac(self):
        for st in json.loads(self.run_("--station", "shipped").stdout):
            heard = json.loads(subprocess.run([str(MUSIC), "--stream-check", st["url"]], env={**self.env, "LACQUER_AO": "null", "QT_QPA_PLATFORM": "offscreen"},
                                              capture_output=True, text=True, timeout=60).stdout)
            self.assertTrue(heard["playing"] and heard["level"] > 0 and heard["codec"] == "flac", (st, heard))

    def test_stations_the_user_adds(self):
        for st in json.loads(self.run_("--station", "shipped").stdout):                           # theirs alone, for what follows
            self.run_("--station", "remove", st["url"])
        self.assertEqual(json.loads(self.run_("--station", "list").stdout), [])
        self.assertEqual(self.run_("--station", "add", "Night jazz", "https://radio.example/jazz.ogg").returncode, 0)
        self.assertEqual(self.run_("--station", "add", "", "http://radio.example:8000/live").returncode, 0)
        for bad in ("file:///etc/passwd", "/home/me/a.mp3", "javascript:alert(1)", "ftp://radio.example/x", "https://", "not an address"):
            self.assertNotEqual(self.run_("--station", "add", "Bad", bad).returncode, 0, bad)
        got = json.loads(self.run_("--station", "list").stdout)
        self.assertEqual(got, [{"name": "Night jazz", "url": "https://radio.example/jazz.ogg"}, {"name": "http://radio.example:8000/live", "url": "http://radio.example:8000/live"}])
        self.run_("--station", "add", "Jazz at night", "https://radio.example/jazz.ogg")           # the same address again: renamed, not doubled
        self.assertEqual(json.loads(self.run_("--station", "list").stdout)[0]["name"], "Jazz at night")
        self.assertEqual(self.run_("--station", "remove", "https://radio.example/jazz.ogg").returncode, 0)
        self.assertEqual(len(json.loads(self.run_("--station", "list").stdout)), 1)

    def test_a_podcast_feed_is_read_for_its_episodes(self):
        feed = Path(self.home.name) / "feed.xml"
        feed.write_text('''<?xml version="1.0"?>
<rss version="2.0" xmlns:itunes="http://www.itunes.com/dtds/podcast-1.0.dtd"><channel>
<title>Slow Radio &amp; Friends</title><link>https://pod.example</link>
<image><title>the picture, not the show</title></image>
<item><title>Episode two</title><pubDate>Tue, 08 Dec 2026 07:00:00 GMT</pubDate><itunes:duration>1:02:03</itunes:duration>
  <enclosure url="https://pod.example/2.mp3" type="audio/mpeg" length="123"/></item>
<item><title>Episode one</title><itunes:duration>754</itunes:duration><enclosure url="https://pod.example/1.mp3" type="audio/mpeg"/></item>
<item><title>A post with nothing to play</title></item>
<item><title>A local file is not an episode</title><enclosure url="file:///etc/passwd"/></item>
</channel></rss>''')
        got = json.loads(self.run_("--feed-parse", str(feed), "https://pod.example/feed").stdout)
        self.assertEqual(got["title"], "Slow Radio & Friends")
        self.assertEqual([e["title"] for e in got["episodes"]], ["Episode two", "Episode one"])
        self.assertEqual(got["episodes"][0], {"title": "Episode two", "url": "https://pod.example/2.mp3", "date": "Tue, 08 Dec 2026 07:00:00 GMT", "length": 3723})
        self.assertEqual(got["episodes"][1]["length"], 754)
        broken = Path(self.home.name) / "broken.xml"
        broken.write_text("<rss><channel><title>Cut off</title><item><title>half")
        self.assertEqual(json.loads(self.run_("--feed-parse", str(broken), "https://x.example/f").stdout)["episodes"], [])

    def test_tags_are_written_and_the_old_file_is_kept(self):
        song = Path(self.home.name) / "music/song.flac"
        song.parent.mkdir()
        subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "sine=frequency=300:duration=3", "-metadata", "title=Old name", "-metadata", "artist=Someone",
                        "-metadata", "genre=Test", "-y", str(song)], check=True)
        before = song.read_bytes()
        r = self.run_("--retag", str(song), "title=New name", "album=A record", "track=4", "date=2024")
        self.assertEqual(r.returncode, 0, r.stderr)
        tags = json.loads(self.run_("--debug-tags", str(song)).stdout)[0]
        self.assertEqual((tags["title"], tags["album"], tags["track"], tags["year"]), ("New name", "A record", 4, "2024"))
        self.assertEqual((tags["artist"], tags["genre"]), ("Someone", "Test"))                    # what was not named is as it was
        self.assertAlmostEqual(tags["length"], 3.0, delta=0.2)                                    # the sound is the same sound
        kept = list(Path(self.home.name).rglob("song*.flac"))
        old = [p for p in kept if p != song]
        self.assertEqual(len(old), 1, [str(p) for p in kept])                                    # in the Trash (the test's own) or beside it
        self.assertEqual(old[0].read_bytes(), before)
        self.assertEqual(list(song.parent.glob(".*lacquer-tags*")), [])                            # nothing half written is left
        self.assertNotEqual(self.run_("--retag", str(song), "comment=nope").returncode, 0)          # only the tags it knows
        self.assertNotEqual(self.run_("--retag", str(Path(self.home.name) / "missing.flac"), "title=x").returncode, 0)
        text = Path(self.home.name) / "music/notes.txt"
        text.write_text("not a song")
        self.assertNotEqual(self.run_("--retag", str(text), "title=x").returncode, 0)
        self.assertEqual(text.read_text(), "not a song")


@unittest.skipUnless(shutil.which("ffmpeg"), "ffmpeg is not installed")
class Playing(unittest.TestCase):
    """The player itself: a moment of real playing (into no sound card: LACQUER_AO=null), the window drawn offscreen,
    and the desktop's way in (MPRIS) on a session bus of the test's own."""
    @classmethod
    def setUpClass(cls):
        built = build()
        if built.returncode != 0 or not MUSIC.exists():
            raise unittest.SkipTest("lacquer cannot be built here: " + built.stderr[-200:])
        cls.tmp = tempfile.TemporaryDirectory()
        cls.lib = Path(cls.tmp.name) / "library"
        cls.songs = []
        # the first two songs' folder has a picture; the third song sits alone in a folder without one
        for i, (title, freq) in enumerate((("One", 220), ("Two", 330), ("Three", 440)), 1):
            f = cls.lib / (f"Band/Record/{i:02d}.flac" if i < 3 else f"Band/Loose/{i:02d}.flac")
            f.parent.mkdir(parents=True, exist_ok=True)
            subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", f"sine=frequency={freq}:duration=6", "-metadata", f"title={title}", "-metadata", "artist=Band",
                            "-metadata", "album=Record", "-metadata", "genre=Test", "-metadata", f"track={i}", "-y", str(f)], check=True)
            cls.songs.append(str(f))
        subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "color=c=0x7755cc:s=300x300", "-frames:v", "1", "-y", str(cls.lib / "Band/Record/cover.png")], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def setUp(self):
        self.home = tempfile.TemporaryDirectory()
        h = self.home.name
        self.env = {"HOME": h, "XDG_CACHE_HOME": h + "/cache", "XDG_STATE_HOME": h + "/state", "XDG_DATA_HOME": h + "/data", "XDG_CONFIG_HOME": h + "/config",
                    "XDG_RUNTIME_DIR": h, "PATH": os.environ["PATH"], "QT_QPA_PLATFORM": "offscreen", "LACQUER_AO": "null"}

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

    def test_the_next_song_begins_without_a_gap_and_the_queue_is_remembered(self):
        short = Path(self.home.name) / "short.flac"
        subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "sine=frequency=500:duration=2", "-metadata", "title=Short", "-y", str(short)], check=True)
        r = subprocess.run([str(MUSIC), "--gapless-check", str(short), self.songs[1]], env=self.env, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        got = json.loads(r.stdout)
        self.assertTrue(got["second"], got)                                       # it went on by itself
        self.assertFalse(got["idleBetween"])                                      # and the player was never silent between the two
        self.assertEqual(got["firstCounted"], 1)                                  # the first was heard to its end: one play
        self.assertEqual(got["changes"], 1)                                       # one change of song since it began
        self.assertEqual(got["session"]["queue"], [str(short), self.songs[1]])    # what a next start picks up again
        self.assertEqual(got["session"]["at"], 1)
        self.assertGreater(got["session"]["position"], 0.2)

    def test_now_playing_has_the_queue_at_its_side_and_the_bar_under_it(self):
        folder = Path(self.home.name) / "record"
        folder.mkdir()
        for n in range(1, 6):
            subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", f"sine=frequency={200 + 50 * n}:duration=20", "-metadata", f"title=Number {n}",
                            "-metadata", "artist=The Players", "-metadata", "album=A Record", "-metadata", "date=1962", "-metadata", f"track={n}", "-y", str(folder / f"0{n}.flac")], check=True)
        r = subprocess.run([str(MUSIC), "--now-check", str(folder)], env={**self.env, "QT_QPA_PLATFORM": "offscreen"}, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        got = json.loads(r.stdout)
        self.assertEqual(got["guessing"], 0)      # a song called <img src=…> is shown as those letters, never drawn as a picture
        lib, now, back, again = got["library"], got["now"], got["back"], got["again"]
        for page in (lib, now, back, again):                                                      # the bar stays where it is, whatever is over it
            self.assertTrue(page["bar"] and page["seekInBar"] and page["buttonsInBar"] and page["seekShown"] and page["buttonsShown"], page)
        self.assertEqual((now["title"], now["by"], now["meta"]), ("Number 2", "The Players", "A Record  ·  1962"))
        self.assertEqual((now["panel"], now["rows"], now["first"]), (True, 3, "Number 3"))        # the queue from the next song on
        self.assertEqual(now["head"], "Up next  ·  3 songs  ·  1:00")
        self.assertEqual(now["next"], "Number 3  ·  The Players")                                 # what comes out of the noise
        self.assertTrue(now["wave"], now)                                                         # the song's shape is known by then
        self.assertFalse(lib["panel"] or back["panel"])
        self.assertEqual((again["panel"], again["rows"]), (True, 3))

    def test_the_library_is_albums_patched_together(self):
        lib = Path(self.home.name) / "records"
        for artist, album, year, genre in (("Abel", "Blue Hours", 1961, "Jazz"), ("Abel", "Lantern Street", 1964, "Jazz"), ("Ida", "Midnight Reeds", 1959, "Jazz"),
                                           ("Tern", "Low Light", 2019, "Ambient"), ("Kell", "Salt Archive", 2021, "Electronic")):
            (lib / album).mkdir(parents=True)
            for n in (1, 2, 3, 4):
                subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", f"sine=frequency={200 + 50 * n}:duration=8", "-metadata", f"title=Song {n}", "-metadata", f"artist={artist}",
                                "-metadata", f"album={album}", "-metadata", f"date={year}", "-metadata", f"genre={genre}", "-metadata", f"track={n}", "-y", str(lib / album / f"0{n}.flac")], check=True)
        state = Path(self.home.name) / "state/lacquer"
        state.mkdir(parents=True, exist_ok=True)
        (state / "after.json").write_text(json.dumps({"Blue Hours\nAbel": {"Low Light\nTern": 5}}))
        r = subprocess.run([str(MUSIC), "--cables-check", str(lib)], env={**self.env, "QT_QPA_PLATFORM": "offscreen"}, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        got = json.loads(r.stdout)
        start = got["start"]
        self.assertEqual((start["middle"], start["shown"], start["cords"]), ("Blue Hours", 5, True))
        why = {n["album"]: n["why"] for n in start["near"]}
        self.assertEqual((why["Lantern Street"], why["Low Light"], why["Midnight Reeds"]), ("Abel", "often next", "Jazz"))      # its artist, what was heard after it, its genre
        self.assertEqual(why["Salt Archive"], "")                                                 # near by nothing: there, and nothing is claimed
        self.assertEqual(got["clicked"]["middle"], start["near"][0]["album"])                     # a click puts it in the middle,
        opened = got["opened"]
        self.assertEqual((opened["cords"], opened["songs"], opened["head"], opened["back"]), (False, 4, got["clicked"]["middle"], True))      # a second opens it
        self.assertEqual((got["closed"]["cords"], got["closed"]["middle"], got["closed"]["back"]), (True, opened["head"], False))
        self.assertEqual((got["nothing"]["note"], got["cleared"]["note"]), ("Nothing is called that", ""))
        self.assertNotEqual(got["right"]["middle"], got["closed"]["middle"])                      # an arrow goes along a cord
        self.assertEqual((got["played"]["queue"], got["played"]["playing"]), (4, "Song 1"))       # play plays the one in the middle
        self.assertEqual(got["next"], ["Song 2", "Song 3", "Song 4"])
        self.assertEqual(got["earlier"], ["Song 3", "Song 2", "Song 4"])
        self.assertEqual(got["later"], ["Song 2", "Song 3", "Song 4"])
        self.assertEqual(got["taken"], ["Song 3", "Song 4"])
        self.assertTrue(got["wheelKeepsPicture"])                                                 # the wheel scrolls the queue, it does not change the picture behind it

    def test_five_seconds_on_and_back_and_a_click_on_the_bar(self):
        long = Path(self.home.name) / "long.flac"
        subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "sine=frequency=300:duration=40", "-metadata", "title=Long", "-y", str(long)], check=True)
        r = subprocess.run([str(MUSIC), "--seek-check", str(long)], env=self.env, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        got = json.loads(r.stdout)
        self.assertTrue(5.5 < got["forward"] < 8, got)                           # about 0.7 s in, then five seconds on
        self.assertTrue(1.0 < got["back"] < 4, got)                              # and five back
        self.assertTrue(got["start"] < 1.5, got)                                 # never before the start
        self.assertTrue(29 < got["click"] < 32.5, got)                           # a click at three quarters of the bar goes there
        self.assertLessEqual(got["end"], got["length"], got)                     # a skip past the end stops half a second short of it (the song then ends by itself)

    def test_now_playing_draws(self):
        shot = Path(self.home.name) / "now.png"
        r = subprocess.run([str(MUSIC), "--shot-now", str(shot), str(self.lib)], env=self.env, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertGreater(shot.stat().st_size, 15000)

    def test_the_window_draws(self):
        shot = Path(self.home.name) / "window.png"
        r = subprocess.run([str(MUSIC), "--shot", str(shot), str(self.lib)], env=self.env, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertGreater(shot.stat().st_size, 20000)

    @unittest.skipUnless(shutil.which("dbus-run-session") and shutil.which("gdbus"), "no private session bus to be had")
    def test_the_desktop_reaches_it(self):
        dest, obj = "org.mpris.MediaPlayer2.lacquer", "/org/mpris/MediaPlayer2"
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
"{MUSIC}" "{self.songs[2]}"; echo "second-start $?"; sleep 1
echo "meta3 $(get Metadata)"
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
        self.assertIn("'mpris:artUrl': <'file://", out.get("meta1", ""))            # the album's picture, as a file a panel can show
        art = out["meta1"].split("'mpris:artUrl': <'file://")[1].split("'")[0]
        self.assertTrue(art.startswith(self.home.name + "/cache/lacquer/covers/") and art.endswith(".jpg"), art)
        self.assertNotIn("mpris:artUrl", out.get("meta3", ""))                      # a song with no picture names none
        self.assertIn("Band", out.get("meta1", ""))
        self.assertIn("Paused", out.get("status2", ""))
        self.assertIn("'xesam:title': <'Two'>", out.get("meta2", ""))                # Next went to the second song
        self.assertIn("Playing", out.get("status3", ""))
        self.assertIn("LACQUER", out.get("identity", ""))
        self.assertEqual(out.get("second-start"), "0")                             # a second start ends at once…
        self.assertIn("'xesam:title': <'Three'>", out.get("meta3", ""))              # …and its file plays in the one that runs
        self.assertNotIn("still running", r.stdout)                                # Quit ends it


class OnItsOwn(unittest.TestCase):
    """LACQUER outside ReviSH: a look of its own when no shell has written one, the files it kept under its old name
    moved over once, and an install for one user that needs no root. Everything in temporary folders."""
    @classmethod
    def setUpClass(cls):
        built = build()
        if built.returncode != 0 or not MUSIC.exists():
            raise unittest.SkipTest("lacquer cannot be built here: " + built.stderr[-200:])

    def setUp(self):
        self.home = tempfile.TemporaryDirectory()
        h = self.home.name
        self.env = {"HOME": h, "XDG_CACHE_HOME": h + "/cache", "XDG_STATE_HOME": h + "/state", "XDG_DATA_HOME": h + "/data", "XDG_CONFIG_HOME": h + "/config",
                    "XDG_RUNTIME_DIR": h, "PATH": os.environ["PATH"], "QT_QPA_PLATFORM": "offscreen", "LACQUER_AO": "null"}

    def tearDown(self):
        self.home.cleanup()

    def test_what_was_kept_under_the_old_name_moves_over_once(self):
        h = Path(self.home.name)
        (h / "config/revish-music").mkdir(parents=True)
        (h / "config/revish-music/eq.json").write_text(json.dumps({"current": "Mine", "on": True, "profiles": {"Mine": [1, 2, 3, 4, 5, 6, 5, 4, 3, 2]}}))
        (h / "data/revish-music/playlists").mkdir(parents=True)
        (h / "data/revish-music/playlists/Old list.m3u8").write_text("#EXTM3U\n/music/a.flac\n")
        r = subprocess.run([str(MUSIC), "--eq", "list"], env=self.env, capture_output=True, text=True, timeout=60)
        mine = {p["name"]: p for p in json.loads(r.stdout)}["Mine"]
        self.assertTrue(mine["current"])                                           # the equaliser came along
        self.assertFalse((h / "config/revish-music").exists())
        self.assertEqual(json.loads(subprocess.run([str(MUSIC), "--playlist", "list"], env=self.env, capture_output=True, text=True).stdout), ["Old list"])
        # a second time there is nothing to move, and what is under the new name is never overwritten by an old folder
        (h / "config/revish-music").mkdir()
        (h / "config/revish-music/eq.json").write_text(json.dumps({"current": "Flat", "profiles": {}}))
        again = {p["name"]: p for p in json.loads(subprocess.run([str(MUSIC), "--eq", "list"], env=self.env, capture_output=True, text=True).stdout)}
        self.assertIn("Mine", again)
        self.assertTrue((h / "config/revish-music/eq.json").exists())

    def test_its_settings_are_the_users_not_a_looks(self):
        # inside a ReviSH session XDG_CONFIG_HOME is the look's private folder; the real one is named beside it
        h = Path(self.home.name)
        profile, real = h / "config/revish/profiles/native", h / "realconfig"
        (profile / "revish-music").mkdir(parents=True)
        (profile / "revish-music/stations.json").write_text(json.dumps([{"name": "Kept", "url": "https://radio.example/kept"}]))
        env = {**self.env, "XDG_CONFIG_HOME": str(profile), "REVISH_BASE_CONFIG_HOME": str(real)}
        got = json.loads(subprocess.run([str(MUSIC), "--station", "list"], env=env, capture_output=True, text=True, timeout=60).stdout)
        self.assertEqual(got[0], {"name": "Kept", "url": "https://radio.example/kept"})      # what was in the look's folder came out
        shipped = len(got) - 1                                                               # with the stations that come along after it
        self.assertTrue((real / "lacquer/stations.json").exists())
        self.assertFalse((profile / "revish-music").exists())
        subprocess.run([str(MUSIC), "--station", "add", "New", "https://radio.example/new"], env=env, capture_output=True, timeout=60)
        self.assertEqual(len(json.loads((real / "lacquer/stations.json").read_text())), 2 + shipped)
        self.assertFalse((profile / "lacquer").exists())                             # nothing is written into the look's folder again

    def test_what_it_remembers_is_one_set_inside_a_session_and_outside(self):
        h = Path(self.home.name)
        own, private = h / "realstate/lacquer", h / "realstate/zoria/native/lacquer"
        own.mkdir(parents=True), private.mkdir(parents=True)
        same = {"plays": 4, "last": 50, "added": 7}
        (own / "stats.json").write_text(json.dumps({"/a": {"plays": 1, "last": 100, "added": 9, "rating": 2}, "/b": {"added": 5}, "/same": same}))
        (private / "stats.json").write_text(json.dumps({"/a": {"plays": 3, "last": 200, "added": 3, "rating": 5}, "/b": {"added": 5}, "/c": {"plays": 2, "last": 60, "added": 1}, "/same": same}))
        (own / "session.json").write_text(json.dumps({"queue": ["old"], "at": 0}))
        os.utime(own / "session.json", (1000, 1000))
        (private / "session.json").write_text(json.dumps({"queue": ["new"], "at": 0}))
        (own / "after.json").write_text(json.dumps({"x": {"y": 1}}))
        (private / "after.json").write_text(json.dumps({"x": {"y": 2, "z": 1}}))
        before = {f.name: f.read_text() for f in private.iterdir()}
        env = {**self.env, "XDG_STATE_HOME": str(private.parent), "ZORIA_BASE_STATE_HOME": str(h / "realstate")}
        for _ in range(2):                                                                        # a second start adds nothing twice
            subprocess.run([str(MUSIC), "--eq", "list"], env=env, capture_output=True, timeout=60)
            got = json.loads((own / "stats.json").read_text())
            self.assertEqual(got, {"/a": {"plays": 4, "last": 200, "added": 3, "rating": 5}, "/b": {"added": 5}, "/c": {"plays": 2, "last": 60, "added": 1}, "/same": same})
            self.assertEqual(json.loads((own / "after.json").read_text()), {"x": {"y": 3, "z": 1}})
            self.assertEqual(json.loads((own / "session.json").read_text())["queue"], ["new"])    # the queue that was left last
            self.assertEqual(private.resolve(), own.resolve())                                    # an older one, started in the session, finds the same set
            aside = [d for d in private.parent.iterdir() if d.name.startswith("lacquer.")]
            self.assertEqual([{f.name: f.read_text() for f in d.iterdir()} for d in aside], [before])       # and what was there is kept as it was

    def test_it_has_a_look_of_its_own_and_takes_a_shells_when_there_is_one(self):
        from PIL import Image
        lib = Path(self.home.name) / "lib"
        lib.mkdir()
        subprocess.run(["ffmpeg", "-v", "quiet", "-f", "lavfi", "-i", "sine=frequency=300:duration=3", "-metadata", "title=One", "-y", str(lib / "one.flac")], check=True)
        alone = Path(self.home.name) / "alone.png"
        subprocess.run([str(MUSIC), "--shot-as", "songs", str(alone), str(lib)], env=self.env, capture_output=True, text=True, timeout=60)
        self.assertEqual(Image.open(alone).convert("RGB").getpixel((600, 420)), (0x1b, 0x1e, 0x24))     # its own slate (the track list's ground, below the one song: its row holds the random name of the folder)
        state = Path(self.home.name) / "state/revish"
        state.mkdir(parents=True, exist_ok=True)
        (state / "app-theme.json").write_text(json.dumps({"dark": False, "bg": "#f4f1ea", "bgAlt": "#fbf9f5", "fg": "#2b2924", "accent": "#c4420a", "lineDim": "#d6cfc1",
                                                           "fgDim": "#6f6a60", "font": "sans-serif", "radius": 6}))
        inside = Path(self.home.name) / "inside.png"
        subprocess.run([str(MUSIC), "--shot-as", "songs", str(inside), str(lib)], env=self.env, capture_output=True, text=True, timeout=60)
        self.assertEqual(Image.open(inside).convert("RGB").getpixel((600, 420)), (0xfb, 0xf9, 0xf5))    # the shell's look, as written

    def test_the_look_is_the_running_sessions_however_it_was_started(self):
        state = Path(self.home.name) / ".local/state"
        for where, accent, age in (("zoria", "#33ff33", 900), ("zoria/labwc/zoria", "#f08a24", 600), ("zoria/native/zoria", "#e8ecf0", 5)):
            (state / where).mkdir(parents=True)
            f = state / where / "app-theme.json"
            f.write_text(json.dumps({"accent": accent}))
            os.utime(f, (time.time() - age, time.time() - age))
        bare = {k: v for k, v in self.env.items() if k != "XDG_STATE_HOME"}
        def accent(**more):
            return json.loads(subprocess.run([str(MUSIC), "--debug-theme"], env={**bare, **more}, capture_output=True, text=True, timeout=60).stdout)["accent"]
        self.assertEqual(accent(), "#e8ecf0")                                                     # nothing said of a session: the look written last, not the oldest file
        self.assertEqual(accent(ZORIA_PROFILE_STATE=str(state / "zoria/labwc")), "#f08a24")       # the session names its own
        self.assertEqual(accent(XDG_STATE_HOME=str(state / "zoria/labwc")), "#f08a24")

    def test_it_carries_its_own_icon(self):
        got = subprocess.run([str(MUSIC), "--icon"], env=self.env, capture_output=True, text=True, timeout=60).stdout
        self.assertEqual(got, (ROOT / "packaging/lacquer.svg").read_text())          # the same picture the menu entry names

    def test_the_install_is_one_users_and_comes_away_again(self):
        if os.environ.get("LACQUER_BIN"):
            self.skipTest("the caller ships its own copy: this project's install is not its way in")
        r = subprocess.run(["sh", str(ROOT / "install.sh")], env=self.env, capture_output=True, text=True, timeout=600)
        self.assertEqual(r.returncode, 0, r.stderr)
        h = Path(self.home.name)
        program, entry, icon = h / ".local/bin/lacquer", h / "data/applications/lacquer.desktop", h / "data/icons/hicolor/scalable/apps/lacquer.svg"
        self.assertTrue(os.access(program, os.X_OK))
        self.assertIn(f"Exec={program} %F", entry.read_text())
        self.assertIn("Name=LACQUER", entry.read_text())
        self.assertTrue(icon.exists())
        if shutil.which("desktop-file-validate"):
            self.assertEqual(subprocess.run(["desktop-file-validate", str(entry)], capture_output=True).returncode, 0)
        written = sorted(str(p.relative_to(h)) for p in h.rglob("*") if p.is_file())
        self.assertEqual([w for w in written if not w.endswith(".cache")], [".local/bin/lacquer", "data/applications/lacquer.desktop", "data/icons/hicolor/scalable/apps/lacquer.svg"])
        (h / "config/lacquer").mkdir(parents=True)
        (h / "config/lacquer/eq.json").write_text("{}")
        self.assertEqual(subprocess.run(["sh", str(ROOT / "install.sh"), "--uninstall"], env=self.env, capture_output=True).returncode, 0)
        self.assertFalse(program.exists() or entry.exists() or icon.exists())
        self.assertTrue((h / "config/lacquer/eq.json").exists())                   # what is yours stays


if __name__ == "__main__":
    unittest.main()
