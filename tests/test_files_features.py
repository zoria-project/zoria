"""INDEX, the file manager (ROADMAP 40): what makes it comfortable. Pinned folders, a folder's own icon, the path
completed as it is typed, what was opened lately, three views, thumbnails of pictures and films, properties, new
files. The window runs offscreen in a temporary home; nothing of yours is read or written."""
import hashlib
import json
import os
import shutil
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FILES = Path(os.environ.get("REVISH_FILES_BIN") or ROOT / "bin/revish-files")      # another build of it (one with sanitizers), when asked


def setUpModule():
    subprocess.run(["sh", str(ROOT / "scripts/build-apps.sh"), "--if-stale", "--only", "files"], check=True)


class Base(unittest.TestCase):
    def setUp(self):
        t = tempfile.TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.tmp = Path(t.name).resolve()
        self.here = self.tmp / "here"
        self.here.mkdir()
        self.bare = self.tmp / "root"                              # a root with no scripts: none of the ecosystem's actions
        self.bare.mkdir()
        self.prefs = self.tmp / "config/revish/index.json"

    def run_files(self, *args, **extra):
        env = dict(os.environ, QT_QPA_PLATFORM="offscreen", REVISH_FILES_DRIVES="", HOME=str(self.tmp), XDG_DATA_HOME=str(self.tmp / "data"),
                   XDG_CONFIG_HOME=str(self.tmp / "config"), XDG_STATE_HOME=str(self.tmp / "state"), XDG_CACHE_HOME=str(self.tmp / "cache"),
                   REVISH_FILES_ROOT=str(self.bare), REVISH_FILES_GVFS=str(self.tmp / "no-servers"))
        env.update(extra)
        r = subprocess.run([str(FILES), *map(str, args)], env=env, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        return json.loads(r.stdout)

    def dump(self, *args, **extra):
        return self.run_files(*args, "--dump-json", **extra)

    def do(self, action, *paths, where=None, **extra):
        out = self.run_files(where or self.here, "--action", action, *paths, **extra)
        self.assertTrue(out["ran"], action)
        return out["state"]

    def offered(self, *paths, where=None):
        return [a["id"] for a in self.run_files(where or self.here, "--list-actions", *paths)["all"]]


class Pins(Base):
    def test_a_folder_is_pinned_shown_kept_and_let_go(self):
        work = self.here / "work stuff"
        work.mkdir()
        self.assertIn("pin", self.offered(work))
        state = self.do("pin", work)
        places = [(p["label"], p["path"]) for p in state["places"]]
        self.assertIn(("work stuff", str(work)), places)
        self.assertLess(places.index(("work stuff", str(work))), places.index(("Devices", "")))   # among the places, not the drives
        self.assertEqual(json.loads(self.prefs.read_text())["pins"], [str(work)])
        self.assertIn(("work stuff", str(work)), [(p["label"], p["path"]) for p in self.dump(self.here)["places"]])   # the next window has it
        offered = self.offered(work)
        self.assertIn("unpin", offered)
        self.assertNotIn("pin", offered)
        state = self.do("unpin", work)
        self.assertNotIn(str(work), [p["path"] for p in state["places"]])
        self.assertEqual(json.loads(self.prefs.read_text())["pins"], [])

    def test_the_folder_shown_can_be_pinned_and_a_gone_one_is_not_listed(self):
        state = self.do("pin-here", where=self.here)
        self.assertIn(str(self.here), [p["path"] for p in state["places"]])
        self.assertIn("unpin-here", self.offered())
        shutil.rmtree(self.here)
        self.assertNotIn(str(self.here), [p["path"] for p in self.dump(self.tmp)["places"]])
        self.assertEqual(json.loads(self.prefs.read_text())["pins"], [str(self.here)])   # kept: it shows again when the folder is back

    def test_a_folder_dropped_beside_the_places_is_pinned_and_a_file_is_not(self):
        (self.here / "d").mkdir()
        (self.here / "f.txt").write_text("f")
        state = self.dump(self.here, "--drop-on", "-", self.here / "d", self.here / "f.txt")
        paths = [p["path"] for p in state["places"]]
        self.assertIn(str(self.here / "d"), paths)
        self.assertNotIn(str(self.here / "f.txt"), paths)
        self.assertEqual(state["queue"], [])                       # pinning copies nothing

    def test_files_cannot_be_pinned(self):
        (self.here / "f.txt").write_text("f")
        self.assertFalse({"pin", "unpin", "change-icon"} & set(self.offered(self.here / "f.txt")))


class FolderIcons(Base):
    def test_an_icon_of_its_own_is_kept_in_the_folders_directory_file(self):
        d = self.here / "games"
        d.mkdir()
        self.assertIn("change-icon", self.offered(d))
        state = self.dump(self.here, "--set-icon", "folder-games", d)
        self.assertEqual((d / ".directory").read_text(), "[Desktop Entry]\nIcon=folder-games\n")   # where other file managers look too
        self.assertEqual([e["icon"] for e in state["entries"] if e["name"] == "games"], ["folder-games"])
        picture = self.tmp / "pic.png"
        picture.write_bytes(b"\x89PNG\r\n")
        self.dump(self.here, "--set-icon", picture, d)
        self.assertIn(f"Icon={picture}\n", (d / ".directory").read_text())
        self.dump(self.here, "--set-icon", "", d)                  # the usual icon again: our line gone, and the file with it
        self.assertFalse((d / ".directory").exists())

    def test_what_else_the_file_holds_is_left_alone(self):
        d = self.here / "kept"
        d.mkdir()
        theirs = "[Dolphin]\nTimestamp=2026,1,1,0,0,0\nViewMode=1\n\n[Desktop Entry]\nIcon=folder-red\nComment=mine\n\n[Settings]\nHiddenFilesShown=true\n"
        (d / ".directory").write_text(theirs)
        self.dump(self.here, "--set-icon", "folder-blue", d)
        self.assertEqual((d / ".directory").read_text(), theirs.replace("folder-red", "folder-blue"))
        self.dump(self.here, "--set-icon", "", d)
        self.assertEqual((d / ".directory").read_text(), theirs.replace("Icon=folder-red\n", ""))
        (d / ".directory").write_text("[Dolphin]\nViewMode=1\n")   # no entry section yet: one is added after what is there
        self.dump(self.here, "--set-icon", "folder-green", d)
        self.assertEqual((d / ".directory").read_text(), "[Dolphin]\nViewMode=1\n[Desktop Entry]\nIcon=folder-green\n")

    def test_a_folder_that_cannot_be_written_in_says_so(self):
        if os.geteuid() == 0:
            self.skipTest("root writes everywhere")
        d = self.here / "locked"
        d.mkdir()
        d.chmod(0o555)
        self.addCleanup(d.chmod, 0o755)
        state = self.dump(self.here, "--set-icon", "folder-red", d)
        self.assertIn("could not be kept", state["status"])
        self.assertFalse((d / ".directory").exists())


class TypedPath(Base):
    def complete(self, text, **extra):
        return self.run_files("--complete", text, **extra)

    def test_folders_that_start_with_what_is_typed(self):
        for name in ("Documents", "Downloads", "docs-old", "Music", ".config-extra"):
            (self.tmp / name).mkdir()
        (self.tmp / "Do-not-list.txt").write_text("a file")
        home = str(self.tmp)
        self.assertEqual(self.complete(home + "/Do"), [home + "/docs-old", home + "/Documents", home + "/Downloads"])   # any case, folders only
        self.assertEqual(self.complete(home + "/Docu"), [home + "/Documents"])
        self.assertEqual(self.complete("~/Mu"), [home + "/Music"])
        self.assertEqual(self.complete(home + "/zzz"), [])
        self.assertEqual(self.complete(home + "/missing/x"), [])
        self.assertEqual(self.complete("relative"), [])
        self.assertNotIn(home + "/.config-extra", self.complete(home + "/"))           # hidden ones only when asked for
        self.assertIn(home + "/.config-extra", self.complete(home + "/.c"))
        self.assertIn("/usr", self.complete("/us"))


class TypedPathArrows(Base):
    def typed(self, text, *keys):
        return self.run_files("--type-path", text, *keys)

    def test_arrows_walk_the_suggestions_and_right_takes_one(self):
        for name in ("Documents", "Downloads", "Music"):
            (self.tmp / name).mkdir()
        (self.tmp / "Documents/work").mkdir()
        (self.tmp / "Documents/letters").mkdir()
        home = str(self.tmp)
        # Right at the end of the text takes the first suggestion, with a slash, ready for the next folder
        self.assertEqual(self.typed(home + "/Do", "right"), [home + "/Do", home + "/Documents/"])
        self.assertEqual(self.typed(home + "/Do", "tab"), [home + "/Do", home + "/Documents/"])
        # Down and Up walk them; Right takes the one walked to
        self.assertEqual(self.typed(home + "/Do", "down", "down", "right"), [home + "/Do", home + "/Documents", home + "/Downloads", home + "/Downloads/"])
        self.assertEqual(self.typed(home + "/Do", "up"), [home + "/Do", home + "/Downloads"])                     # Up from the text: the last one
        self.assertEqual(self.typed(home + "/Do", "down", "down", "down"), [home + "/Do", home + "/Documents", home + "/Downloads", home + "/Do"])   # past the end: what was typed
        # an arrow at a time down a path
        self.assertEqual(self.typed(home + "/Do", "right", "right", "right")[-2:], [home + "/Documents/letters/", home + "/Documents/letters/"])
        self.assertEqual(self.typed(home + "/Do", "right", "down", "down", "right")[-1], home + "/Documents/work/")
        # nothing to suggest: the keys are the field's own
        self.assertEqual(self.typed(home + "/zzz", "right", "down", "tab"), [home + "/zzz"] * 4)
        self.assertEqual(self.typed("~/Mu", "right"), ["~/Mu", home + "/Music/"])


class Lately(Base):
    def test_what_was_opened_here_is_listed_newest_first(self):
        for name in ("one.txt", "two.txt", "three.txt"):
            (self.here / name).write_text(name)
        self.assertEqual(self.dump("recent:///")["entries"], [])
        for name in ("one.txt", "two.txt", "one.txt"):
            self.do("open", self.here / name)
            time.sleep(1.05)
        state = self.dump("recent:///")
        self.assertEqual([e["name"] for e in state["entries"]], ["one.txt", "two.txt"])   # once each, the latest opening counts
        self.assertEqual((state["path"], state["title"], state["crumbs"]), ("recent:///", "Recent — INDEX", [{"label": "Recent", "path": "recent:///"}]))
        self.assertIn(("Recent", "recent:///"), [(p["label"], p["path"]) for p in state["places"]])
        (self.here / "two.txt").unlink()                           # gone since: not listed
        self.assertEqual([e["name"] for e in self.dump("recent:///")["entries"]], ["one.txt"])

    def test_what_other_programs_opened_is_there_too(self):
        (self.here / "from app.pdf").write_text("x")
        (self.tmp / "data").mkdir()
        (self.tmp / "data/recently-used.xbel").write_text(f"""<?xml version="1.0" encoding="UTF-8"?>
<xbel version="1.0">
  <bookmark href="file://{self.here}/from%20app.pdf" added="2026-12-01T10:00:00Z" modified="2026-12-02T10:00:00Z" visited="2026-12-03T10:00:00Z"><info/></bookmark>
  <bookmark href="file://{self.here}/never-existed.pdf" added="2026-12-01T10:00:00Z" modified="2026-12-02T10:00:00Z" visited="2026-12-03T10:00:00Z"/>
  <bookmark href="https://example.org/x" added="2026-12-01T10:00:00Z" modified="2026-12-02T10:00:00Z" visited="2026-12-03T10:00:00Z"/>
</xbel>
""")
        self.assertEqual([e["path"] for e in self.dump("recent:///")["entries"]], [str(self.here / "from app.pdf")])

    def test_the_recent_view_offers_no_way_to_lose_the_file(self):
        (self.here / "one.txt").write_text("1")
        self.do("open", self.here / "one.txt")
        acts = [a["id"] for a in self.run_files("recent:///", "--list-actions", self.here / "one.txt")["all"]]
        self.assertTrue({"open", "show-in-folder", "forget", "copy", "copy-path", "properties"} <= set(acts))
        self.assertFalse({"trash", "cut", "rename", "paste", "new-folder", "new-file", "pin-here"} & set(acts))
        out = self.run_files("recent:///", "--action", "forget", self.here / "one.txt")
        self.assertEqual(out["state"]["entries"], [])
        self.assertTrue((self.here / "one.txt").exists())          # forgotten, not deleted
        out = self.run_files("recent:///", "--drop-on", "", self.here / "one.txt", "--dump-json")
        self.assertEqual(out["queue"], [])                         # nothing can be dropped into it


class Views(Base):
    def test_three_views_and_the_last_one_is_remembered(self):
        (self.here / "f.txt").write_text("f")
        self.assertEqual(self.dump(self.here)["view"], "list")
        for view in ("icons", "compact", "list"):
            self.assertEqual(self.dump(self.here, "--view", view)["view"], view)
        self.prefs.parent.mkdir(parents=True)
        self.prefs.write_text(json.dumps({"view": "compact", "hidden": True, "zoom": 2}))
        (self.here / ".dot").write_text("d")
        state = self.dump(self.here)
        self.assertEqual((state["view"], state["hidden"]), ("compact", True))
        self.assertEqual([e["name"] for e in state["entries"]], [".dot", "f.txt"])
        self.prefs.write_text("not json at all")                   # a broken file: the usual settings, no crash
        self.assertEqual(self.dump(self.here)["view"], "list")

    def test_pictures_of_every_view_can_be_made(self):
        (self.here / "f.txt").write_text("f")
        (self.here / "folder").mkdir()
        for view in ("list", "icons", "compact"):
            shot = self.tmp / f"{view}.png"
            env = dict(os.environ, QT_QPA_PLATFORM="offscreen", REVISH_FILES_DRIVES="", HOME=str(self.tmp), XDG_DATA_HOME=str(self.tmp / "data"),
                       XDG_CONFIG_HOME=str(self.tmp / "config"), XDG_STATE_HOME=str(self.tmp / "state"), XDG_CACHE_HOME=str(self.tmp / "cache"),
                       REVISH_FILES_ROOT=str(self.bare))
            r = subprocess.run([str(FILES), str(self.here), "--view", view, "--shot", str(shot)], env=env, capture_output=True, text=True, timeout=60)
            self.assertEqual(r.returncode, 0, r.stderr)
            self.assertGreater(shot.stat().st_size, 2000, view)


class Thumbnails(Base):
    def picture(self, path, size=(640, 360), colour=(200, 30, 30)):
        from PIL import Image
        Image.new("RGB", size, colour).save(path)

    def thumb_of(self, path):
        uri = "file://" + "/".join(__import__("urllib.parse").parse.quote(part) for part in str(path).split("/"))
        return self.tmp / "cache/thumbnails/large" / (hashlib.md5(uri.encode()).hexdigest() + ".png")

    def test_a_picture_shows_itself_and_its_thumbnail_is_kept_the_standard_way(self):
        from PIL import Image
        pic = self.here / "holiday photo.png"
        self.picture(pic)
        (self.here / "notes.txt").write_text("text")
        (self.here / "broken.png").write_bytes(b"not a picture")
        (self.here / "empty.jpg").write_bytes(b"")
        state = self.dump(self.here)
        by_name = {e["name"]: e["thumb"] for e in state["entries"]}
        self.assertEqual(by_name, {"holiday photo.png": True, "notes.txt": False, "broken.png": False, "empty.jpg": False})
        kept = self.thumb_of(pic)
        self.assertTrue(kept.exists(), list((self.tmp / "cache").rglob("*")))
        with Image.open(kept) as im:
            self.assertEqual(im.size, (256, 144))                  # the long side to 256, its shape kept
            self.assertEqual(im.text["Thumb::URI"], "file://" + str(self.here) + "/holiday%20photo.png")
            self.assertEqual(im.text["Thumb::MTime"], str(int(pic.stat().st_mtime)))
            self.assertEqual(im.convert("RGB").getpixel((100, 70)), (200, 30, 30))
        self.assertEqual(sorted(p.name for p in self.here.iterdir()), ["broken.png", "empty.jpg", "holiday photo.png", "notes.txt"])   # nothing beside the files
        self.assertEqual(oct(kept.stat().st_mode & 0o777), "0o600")

    def test_a_window_on_screen_makes_only_the_thumbnails_it_shows(self):
        from PIL import Image
        img = Image.new("RGB", (40, 30), (10, 120, 200))
        for i in range(400):
            img.save(self.here / f"photo {i:03}.png")
        for view in ("list", "icons", "compact"):
            state = self.dump(self.here, "--view", view, "--lazy-thumbs")
            made = [e["name"] for e in state["entries"] if e["thumb"]]
            self.assertGreater(len(made), 0, view)
            self.assertLess(len(made), 200, view)                   # not the whole folder
            self.assertIn("photo 000.png", made, view)              # the top of the list, which is what shows
            self.assertNotIn("photo 399.png", made, view)
        self.assertEqual(sum(e["thumb"] for e in self.dump(self.here)["entries"]), 400)   # with no screen to go by: all, as before

    def test_a_changed_picture_gets_a_new_thumbnail_and_a_kept_one_is_reused(self):
        from PIL import Image
        pic = self.here / "p.png"
        self.picture(pic, colour=(10, 200, 10))
        self.dump(self.here)
        kept = self.thumb_of(pic)
        first = kept.stat().st_mtime_ns
        time.sleep(0.05)
        self.dump(self.here)
        self.assertEqual(kept.stat().st_mtime_ns, first)           # still good: not made again
        self.picture(pic, colour=(10, 10, 200))
        os.utime(pic, (pic.stat().st_atime, pic.stat().st_mtime + 5))
        self.dump(self.here)
        with Image.open(kept) as im:
            self.assertEqual(im.convert("RGB").getpixel((50, 50)), (10, 10, 200))

    def test_a_small_picture_is_not_blown_up_and_the_cache_is_not_thumbnailed(self):
        from PIL import Image
        self.picture(self.here / "tiny.png", size=(40, 20))
        self.dump(self.here)
        with Image.open(self.thumb_of(self.here / "tiny.png")) as im:
            self.assertEqual(im.size, (40, 20))
        cache = self.tmp / "cache/thumbnails/large"
        before = sorted(p.name for p in cache.iterdir())
        state = self.dump(cache)                                   # looking into the cache makes no thumbnails of thumbnails
        self.assertFalse(any(e["thumb"] for e in state["entries"]))
        self.assertEqual(sorted(p.name for p in cache.iterdir()), before)

    @unittest.skipUnless(shutil.which("ffmpeg"), "no ffmpeg here to make a film with")
    def test_a_film_shows_a_frame_of_itself(self):
        from PIL import Image
        film = self.here / "clip.mp4"
        made = subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-f", "lavfi", "-i", "color=c=blue:s=320x240:d=2:r=10", "-pix_fmt", "yuv420p", str(film)],
                              capture_output=True, text=True, timeout=60)
        if made.returncode != 0 or not film.exists():
            self.skipTest("ffmpeg could not make the test film: " + made.stderr[-200:])
        (self.here / "not-a-film.mkv").write_bytes(b"nothing a player could read")
        state = self.dump(self.here)
        self.assertEqual({e["name"]: e["thumb"] for e in state["entries"]}, {"clip.mp4": True, "not-a-film.mkv": False})
        with Image.open(self.thumb_of(film)) as im:
            self.assertEqual(im.size[0], 256)
            r, g, b = im.convert("RGB").getpixel((im.size[0] // 2, im.size[1] // 2))
            self.assertGreater(b, 150)
            self.assertLess(r + g, 120)
        self.assertEqual([p.name for p in (self.tmp / "cache/thumbnails/large").iterdir() if p.name.startswith(".making")], [])

    def test_the_trash_and_recent_views(self):
        pic = self.here / "p.png"
        self.picture(pic)
        self.do("open", pic)
        self.assertEqual([e["thumb"] for e in self.dump("recent:///")["entries"]], [True])


class Things(Base):
    def test_properties_say_what_a_thing_is(self):
        d = self.here / "tree"
        (d / "sub").mkdir(parents=True)
        (d / "a.bin").write_bytes(b"x" * 1000)
        (d / "sub/b.bin").write_bytes(b"y" * 234)
        (d / "link").symlink_to("a.bin")
        (d / "a.bin").chmod(0o640)
        p = self.run_files("--properties", d)
        self.assertEqual((p["name"], p["kind"], p["folder"], p["size"], p["files"], p["folders"]), ("tree", "Folder", str(self.here), 1234, 3, 1))
        f = self.run_files("--properties", d / "a.bin")
        self.assertEqual((f["size"], f["permissions"]), (1000, "rw-r-----"))
        self.assertNotIn("files", f)
        self.assertTrue(self.run_files("--properties", d / "link")["kind"].startswith("Link to "))
        self.assertIn("properties", self.offered(d))

    def test_new_file_new_folder_and_rename_never_take_a_taken_name(self):
        (self.here / "notes.txt").write_text("mine")
        state = self.do("new-file", REVISH_FILES_ANSWER="notes.txt")
        self.assertEqual(((self.here / "notes.txt").read_text(), (self.here / "notes (2).txt").read_text()), ("mine", ""))
        self.do("new-folder", REVISH_FILES_ANSWER="notes.txt")
        self.assertTrue((self.here / "notes (3).txt").is_dir())
        self.assertEqual((self.here / "notes.txt").read_text(), "mine")
        state = self.do("rename", self.here / "notes (2).txt", REVISH_FILES_ANSWER="notes.txt")
        self.assertIn("taken", state["status"])
        self.assertEqual(((self.here / "notes.txt").read_text(), (self.here / "notes (2).txt").read_text()), ("mine", ""))
        self.do("rename", self.here / "notes (2).txt", REVISH_FILES_ANSWER="fresh.txt")
        self.assertTrue((self.here / "fresh.txt").exists() and not (self.here / "notes (2).txt").exists())
        for bad in ("a/b", "", "   "):                             # a name is only a name
            before = sorted(p.name for p in self.here.iterdir())
            self.do("new-file", REVISH_FILES_ANSWER=bad)
            self.do("rename", self.here / "fresh.txt", REVISH_FILES_ANSWER=bad)
            self.assertEqual(sorted(p.name for p in self.here.iterdir()), before, bad)

    def test_compress_through_its_question(self):
        (self.here / "a.txt").write_text("a")
        state = self.do("compress", self.here / "a.txt", REVISH_FILES_ANSWER="packed.tar.gz")
        self.assertEqual((state["queue"][0]["kind"], state["queue"][0]["state"]), ("compress", "done"))
        self.assertTrue((self.here / "packed.tar.gz").exists())


if __name__ == "__main__":
    unittest.main()


class ReviewMode(Base):
    """The explicit queue: with review mode on, what is asked for waits, untouched, until it is run."""

    def test_held_jobs_touch_nothing_until_they_are_run(self):
        other = self.tmp / "other"
        other.mkdir()
        (other / "a.txt").write_text("a")
        (self.here / "gone.txt").write_text("g")
        state = self.dump(self.here, "--hold", "--drop-on", "", other / "a.txt")
        (job,) = state["queue"]
        self.assertEqual((job["kind"], job["state"], state["hold"]), ("copy", "held", True))
        self.assertFalse((self.here / "a.txt").exists())
        self.assertEqual(state["queuePanel"]["head"], "Queue  ·  1 waiting for you")
        # trash is held too, and nothing is in the Trash
        out = self.run_files(self.here, "--hold", "--action", "trash", self.here / "gone.txt")
        self.assertEqual(out["state"]["queue"][0]["state"], "held")
        self.assertTrue((self.here / "gone.txt").exists())
        # undone while it waits: taken out of the queue, the file never went
        out = self.run_files(self.here, "--hold", "--action", "trash", self.here / "gone.txt", "--then", "undo")
        self.assertTrue(out["ran:undo"])
        self.assertEqual([j["state"] for j in out["state"]["queue"]], ["cancelled"])
        self.assertTrue((self.here / "gone.txt").exists())
        # run what waits: both go, in the order they were asked for
        out = self.run_files(self.here, "--hold", "--drop-on", "", other / "a.txt", "--action", "trash", self.here / "gone.txt", "--then", "queue-run")
        self.assertEqual([(j["kind"], j["state"]) for j in out["state"]["queue"]], [("copy", "done"), ("trash", "done")])
        self.assertTrue((self.here / "a.txt").exists() and not (self.here / "gone.txt").exists())

    def test_what_waits_can_be_dropped_and_the_menu_says_so(self):
        other = self.tmp / "other"
        other.mkdir()
        (other / "a.txt").write_text("a")
        acts = [a["id"] for a in self.run_files(self.here, "--hold", "--drop-on", "", other / "a.txt", "--list-actions")["all"]]
        self.assertTrue({"queue-run", "queue-drop"} <= set(acts))
        self.assertFalse({"queue-run", "queue-drop"} & set(self.offered()))
        out = self.run_files(self.here, "--hold", "--drop-on", "", other / "a.txt", "--action", "queue-drop")
        self.assertEqual(out["state"]["queue"][0]["state"], "cancelled")
        self.assertFalse((self.here / "a.txt").exists())

    def test_the_mode_is_remembered_and_off_to_begin_with(self):
        self.assertFalse(self.dump(self.here)["hold"])
        self.prefs.parent.mkdir(parents=True)
        self.prefs.write_text(json.dumps({"hold": True}))
        state = self.dump(self.here)
        self.assertTrue(state["hold"])
        self.assertTrue(state["queuePanel"]["shown"])               # the panel is there, saying what the mode does
        self.assertIn("Review mode", state["queuePanel"]["head"])


class Undo(Base):
    def test_a_copy_is_undone_into_the_trash_and_a_move_goes_back(self):
        other = self.tmp / "other"
        other.mkdir()
        (other / "a.txt").write_text("a")
        out = self.run_files(self.here, "--drop-on", "", other / "a.txt", "--action", "undo")
        self.assertTrue(out["ran"])
        self.assertFalse((self.here / "a.txt").exists())
        self.assertEqual(((other / "a.txt").read_text(), (self.tmp / "data/Trash/files/a.txt").read_text()), ("a", "a"))   # the copy, recoverable
        self.assertEqual(out["state"]["undo"], "")                  # an undo has no undo of its own
        out = self.run_files(self.here, "--drop-on", "", other / "a.txt", "--move", "--action", "undo")
        self.assertEqual(((other / "a.txt").read_text(), (self.here / "a.txt").exists()), ("a", False))

    def test_the_trash_is_undone_out_of_the_trash(self):
        (self.here / "doc.txt").write_text("doc")
        out = self.run_files(self.here, "--action", "trash", self.here / "doc.txt", "--then", "undo")
        self.assertEqual((self.here / "doc.txt").read_text(), "doc")
        self.assertEqual(list((self.tmp / "data/Trash/files").iterdir()) + list((self.tmp / "data/Trash/info").iterdir()), [])

    def test_a_move_back_never_lands_on_a_file_that_took_its_place(self):
        other = self.tmp / "other"
        other.mkdir()
        (other / "a.txt").write_text("moved")
        env_json = self.run_files(self.here, "--drop-on", "", other / "a.txt", "--move", "--dump-json")
        self.assertEqual(env_json["undo"], "Move a.txt to here")
        # (a second window has no memory of it: undo lives with the window that did the thing)
        self.assertEqual(self.dump(self.here)["undo"], "")

    def test_new_folder_rename_and_links_can_be_undone(self):
        (self.here / "a.txt").write_text("a")
        out = self.run_files(self.here, "--action", "new-folder", "--then", "undo", REVISH_FILES_ANSWER="made")
        self.assertFalse((self.here / "made").exists())
        out = self.run_files(self.here, "--action", "rename", self.here / "a.txt", "--then", "undo", REVISH_FILES_ANSWER="b.txt")
        self.assertEqual(sorted(p.name for p in self.here.iterdir()), ["a.txt"])
        out = self.run_files(self.here, "--copied", self.here / "a.txt", "--action", "paste-link")
        link = self.here / "a (2).txt"
        self.assertEqual((link.is_symlink(), os.readlink(link), out["state"]["undo"]), (True, str(self.here / "a.txt"), "Link a (2).txt"))

    def test_nothing_to_undo_says_so_and_a_permanent_delete_is_not_offered_back(self):
        self.assertNotIn("undo", self.offered())
        state = self.dump(self.here)
        self.assertEqual(state["undo"], "")


class PlacesOrder(Base):
    def labels(self, state):
        out = []
        for p in state["places"]:
            if p["label"] == "Devices":
                break
            out.append(p["label"])
        return out[1:]

    def test_places_keep_your_order(self):
        for name in ("Documents", "Music", "work"):
            (self.tmp / name).mkdir()
        self.assertEqual(self.labels(self.dump(self.here)), ["Home", "Recent", "Documents", "Music", "Trash"])
        state = self.dump(self.here, "--place-before", self.tmp / "Music", self.tmp)          # Music to the top
        self.assertEqual(self.labels(state), ["Music", "Home", "Recent", "Documents", "Trash"])
        state = self.dump(self.here, "--place-before", self.tmp, "")                          # Home to the end
        self.assertEqual(self.labels(state), ["Music", "Recent", "Documents", "Trash", "Home"])
        state = self.dump(self.here, "--place-before", self.tmp / "work", "recent:///")       # a new one, at a place of your choosing
        self.assertEqual(self.labels(state), ["Music", "work", "Recent", "Documents", "Trash", "Home"])
        self.assertEqual(self.labels(self.dump(self.here)), ["Music", "work", "Recent", "Documents", "Trash", "Home"])   # the next window too

    def test_a_folder_dropped_between_two_places_is_pinned_there(self):
        for name in ("Documents", "proj"):
            (self.tmp / name).mkdir()
        (self.here / "f.txt").write_text("f")
        state = self.dump(self.here, "--drop-on", f"pin-before:{self.tmp}/Documents", self.tmp / "proj", self.here / "f.txt")
        self.assertEqual(self.labels(state), ["Home", "Recent", "proj", "Documents", "Trash"])
        self.assertEqual(state["queue"], [])
        state = self.do("unpin", self.tmp / "proj", where=self.tmp)
        self.assertEqual(self.labels(state), ["Home", "Recent", "Documents", "Trash"])

    def test_a_usual_place_can_be_taken_out_and_pins_of_before_are_kept(self):
        (self.tmp / "old-pin").mkdir()
        self.prefs.parent.mkdir(parents=True)
        self.prefs.write_text(json.dumps({"pins": [str(self.tmp / "old-pin")]}))   # written by an earlier version
        self.assertEqual(self.labels(self.dump(self.here)), ["Home", "Recent", "Trash", "old-pin"])
        state = self.do("unpin-here", where=self.tmp)               # Home itself
        self.assertEqual(self.labels(state), ["Recent", "Trash", "old-pin"])


class Sorting(Base):
    def names(self, *args):
        return [e["name"] for e in self.dump(self.here, *args)["entries"]]

    def test_the_order_is_yours_in_every_view(self):
        (self.here / "zeta").mkdir()
        for name, size, age in (("b.txt", 300, 30), ("A.md", 10, 10), ("c.png", 2000, 20)):
            f = self.here / name
            f.write_bytes(b"x" * size)
            os.utime(f, (time.time() - age * 1000, time.time() - age * 1000))
        self.assertEqual(self.names(), ["zeta", "A.md", "b.txt", "c.png"])            # by name, any case, folders first
        self.prefs.parent.mkdir(parents=True)
        for prefs, want in (({"sort": "size"}, ["zeta", "A.md", "b.txt", "c.png"]), ({"sort": "size", "sortDown": True}, ["zeta", "c.png", "b.txt", "A.md"]),
                            ({"sort": "date"}, ["zeta", "b.txt", "c.png", "A.md"]), ({"sort": "name", "sortDown": True}, ["zeta", "c.png", "b.txt", "A.md"]),
                            ({"sort": "name", "foldersFirst": False}, ["A.md", "b.txt", "c.png", "zeta"]), ({"sort": "nonsense"}, ["zeta", "A.md", "b.txt", "c.png"])):
            self.prefs.write_text(json.dumps(prefs))
            for view in ("list", "icons", "compact"):
                self.assertEqual(self.names("--view", view), want, (prefs, view))


class RenameMany(Base):
    def test_one_pattern_for_several(self):
        for name in ("IMG_1.jpg", "IMG_2.jpg", "notes.txt"):
            (self.here / name).write_text(name)
        paths = [self.here / n for n in ("IMG_1.jpg", "IMG_2.jpg", "notes.txt")]
        self.assertIn("rename-many", self.offered(*paths))
        self.assertNotIn("rename", self.offered(*paths))
        self.do("rename-many", *paths, REVISH_FILES_ANSWER="trip ##")
        self.assertEqual(sorted(p.name for p in self.here.iterdir()), ["trip 01.jpg", "trip 02.jpg", "trip 03.txt"])   # endings kept
        self.assertEqual((self.here / "trip 03.txt").read_text(), "notes.txt")

    def test_nothing_is_renamed_unless_every_name_is_free(self):
        for name in ("a.txt", "b.txt", "taken 1.txt"):
            (self.here / name).write_text(name)
        before = {p.name: p.read_text() for p in self.here.iterdir()}
        state = self.do("rename-many", self.here / "a.txt", self.here / "b.txt", REVISH_FILES_ANSWER="taken #")
        self.assertIn("taken", state["status"])
        self.assertEqual({p.name: p.read_text() for p in self.here.iterdir()}, before)
        for bad in ("x/y #", "   "):
            self.do("rename-many", self.here / "a.txt", self.here / "b.txt", REVISH_FILES_ANSWER=bad)
            self.assertEqual({p.name: p.read_text() for p in self.here.iterdir()}, before, bad)

    def test_names_can_be_swapped_and_the_rename_undone(self):
        (self.here / "x 1.txt").write_text("was x1")
        (self.here / "x 2.txt").write_text("was x2")
        # {name} keeps each old name: a prefix for all
        self.do("rename-many", self.here / "x 1.txt", self.here / "x 2.txt", REVISH_FILES_ANSWER="old {name}")
        self.assertEqual(sorted(p.name for p in self.here.iterdir()), ["old x 1.txt", "old x 2.txt"])
        out = self.run_files(self.here, "--action", "rename-many", self.here / "old x 1.txt", self.here / "old x 2.txt", "--then", "undo",
                             REVISH_FILES_ANSWER="y #")
        self.assertEqual({p.name: p.read_text() for p in self.here.iterdir()}, {"old x 1.txt": "was x1", "old x 2.txt": "was x2"})


class OpenWith(Base):
    def setUp(self):
        super().setUp()
        self.apps = self.tmp / "sys/applications"
        self.apps.mkdir(parents=True)
        self.log = self.tmp / "opened.log"
        stub = self.tmp / "viewer.sh"
        stub.write_text('#!/bin/sh\n{ printf "%s" "$0"; for a in "$@"; do printf " [%s]" "$a"; done; echo; } >> "$OPEN_LOG"\n')
        stub.chmod(0o755)
        for ident, name, mimes, exe in (("viewer.desktop", "Viewer", "text/plain;", f"{stub} --view %f"),
                                        ("editor.desktop", "Editor", "text/plain;text/markdown;", f"{stub} --edit %F"),
                                        ("web.desktop", "Web", "text/html;", f"{stub} %U"),
                                        ("hidden.desktop", "Hidden", "text/plain;", f"{stub} nope")):
            (self.apps / ident).write_text(f"[Desktop Entry]\nType=Application\nName={name}\nExec={exe}\nMimeType={mimes}\n"
                                           + ("NoDisplay=true\n" if ident == "hidden.desktop" else ""))
        # the stand-in programs first, then the system's own data (the list of file kinds lives there; its programs may
        # show up in the lists too, so the tests look only for their own)
        self.extra = {"XDG_DATA_DIRS": f"{self.tmp / 'sys'}:/usr/share", "OPEN_LOG": str(self.log)}
        (self.here / "a b.txt").write_text("text")
        (self.here / "c.txt").write_text("text")

    def acts(self, *paths):
        return {a["id"]: a for a in self.run_files(self.here, "--list-actions", *paths, **self.extra)["all"]}

    def opened(self):
        for _ in range(50):
            if self.log.exists() and self.log.read_text().strip():
                return self.log.read_text().splitlines()
            time.sleep(0.1)
        return []

    def test_the_programs_for_a_kind_are_offered_and_one_can_be_chosen_for_good(self):
        acts = self.acts(self.here / "a b.txt")
        ours = [(a["label"], a["menu"]) for i, a in acts.items() if i in ("open-with:editor.desktop", "open-with:viewer.desktop")]
        self.assertEqual(ours, [("Editor", "Open With"), ("Viewer", "Open With")])
        self.assertNotIn("open-with:hidden.desktop", acts)
        self.assertNotIn("open-with:web.desktop", acts)
        self.assertFalse([i for i in self.acts(self.here) if i.startswith("open-with")])   # nothing selected: nothing to open
        out = self.run_files(self.here, "--action", "always-with:viewer.desktop", self.here / "a b.txt", **self.extra)
        self.assertIn("opens with Viewer", out["state"]["status"])
        self.assertEqual((self.tmp / "config/mimeapps.list").read_text(), "[Default Applications]\ntext/plain=viewer.desktop\n")
        acts = self.acts(self.here / "a b.txt")
        self.assertEqual([a["label"] for i, a in acts.items() if i.startswith("open-with:")][0], "Viewer")   # the chosen one first

    def test_the_program_gets_the_files_the_way_its_entry_asks(self):
        self.run_files(self.here, "--action", "open-with:editor.desktop", self.here / "a b.txt", self.here / "c.txt", **self.extra)
        self.assertEqual(self.opened(), [f"{self.tmp}/viewer.sh [--edit] [{self.here}/a b.txt] [{self.here}/c.txt]"])
        self.log.unlink()
        self.run_files(self.here, "--action", "open-with:viewer.desktop", self.here / "a b.txt", **self.extra)
        self.assertEqual(self.opened(), [f"{self.tmp}/viewer.sh [--view] [{self.here}/a b.txt]"])
        self.assertEqual([e["name"] for e in self.dump("recent:///", **self.extra)["entries"]][:1], ["a b.txt"])   # opening is remembered

    def test_what_else_the_list_of_chosen_programs_holds_is_kept(self):
        cfg = self.tmp / "config"
        cfg.mkdir()
        theirs = "[Added Associations]\nimage/png=gimp.desktop;\n\n[Default Applications]\nimage/png=imv.desktop\ntext/plain=old.desktop\n\n[Removed Associations]\nx=y\n"
        (cfg / "mimeapps.list").write_text(theirs)
        out = self.run_files(self.here, "--action", "always-with:editor.desktop", self.here / "a b.txt", **self.extra)
        self.assertTrue(out["ran"])
        self.assertEqual((cfg / "mimeapps.list").read_text(), theirs.replace("text/plain=old.desktop", "text/plain=editor.desktop"))


class SearchBelow(Base):
    def test_names_are_found_in_the_folder_and_below_it(self):
        deep = self.here / "one/two/three"
        deep.mkdir(parents=True)
        for path in ("Report 2026.txt", "one/report-draft.md", "one/two/three/final REPORT.pdf", "one/other.txt", "one/.hidden-report"):
            (self.here / path).write_text("x")
        (self.here / "reports").mkdir()
        (self.here / "loop").symlink_to(self.here)                 # a link back up: not followed, so the search ends
        state = self.dump(self.here, "--search", "report")
        found = sorted(e["name"] for e in state["entries"])
        self.assertEqual(found, ["Report 2026.txt", "final REPORT.pdf", "report-draft.md", "reports"])   # any case; hidden ones not shown
        self.assertEqual(state["status"], "4 found in here")
        self.assertEqual(state["title"], "Search: report — INDEX")
        self.assertEqual([c["label"] for c in state["crumbs"]][-2:], ["here", "“report”"])
        self.assertEqual(self.dump(self.here, "--search", "nothing-like-this")["status"], "0 found in here")

    def test_what_is_found_can_be_opened_where_it_is_and_trashed_with_a_way_back(self):
        (self.here / "sub").mkdir()
        (self.here / "sub/needle.txt").write_text("n")
        acts = [a["id"] for a in self.run_files(self.here, "--search", "needle", "--list-actions", self.here / "sub/needle.txt")["all"]]
        self.assertTrue({"open", "show-in-folder", "copy", "properties", "trash"} <= set(acts))
        self.assertFalse({"cut", "rename", "forget", "paste", "new-folder", "duplicate"} & set(acts))
        out = self.run_files(self.here, "--search", "needle", "--action", "show-in-folder", self.here / "sub/needle.txt")
        self.assertEqual(out["state"]["path"], str(self.here / "sub"))
        # what was found can go to the Trash from the list (it gives back), and the list no longer shows it
        out = self.run_files(self.here, "--search", "needle", "--action", "trash", self.here / "sub/needle.txt")
        self.assertEqual((out["state"]["entries"], (self.tmp / "data/Trash/files/needle.txt").read_text()), ([], "n"))
        self.assertEqual(out["state"]["empty"], "Nothing found with “needle” in its name")
        out = self.run_files(self.here, "--search", "needle", "--action", "trash", self.here / "sub/needle.txt", "--then", "undo")


class Tabs(Base):
    def test_a_folder_opens_in_a_tab_of_its_own_and_tabs_close(self):
        (self.here / "a").mkdir()
        (self.here / "a/inner.txt").write_text("i")
        state = self.dump(self.here)
        self.assertEqual((state["tabs"], state["tab"]), ([str(self.here)], 0))
        out = self.run_files(self.here, "--action", "open-tab", self.here / "a")
        state = out["state"]
        self.assertEqual((state["tabs"], state["tab"], state["path"]), ([str(self.here), str(self.here / "a")], 1, str(self.here / "a")))
        self.assertEqual([e["name"] for e in state["entries"]], ["inner.txt"])
        out = self.run_files(self.here, "--action", "open-tab", self.here / "a", "--then", "close-tab")
        state = out["state"]
        self.assertEqual((state["tabs"], state["tab"], state["path"]), ([str(self.here)], 0, str(self.here)))   # back on the one that is left
        self.assertNotIn("close-tab", self.offered())              # one tab: nothing to close
        self.assertIn("new-tab", self.offered())


class Permissions(Base):
    def test_nine_letters_set_who_may_do_what(self):
        f = self.here / "script.sh"
        f.write_text("#!/bin/sh\n")
        f.chmod(0o644)
        env = dict(os.environ, QT_QPA_PLATFORM="offscreen", REVISH_FILES_DRIVES="", HOME=str(self.tmp), XDG_CONFIG_HOME=str(self.tmp / "config"), XDG_CACHE_HOME=str(self.tmp / "cache"),
                   XDG_DATA_HOME=str(self.tmp / "data"), XDG_STATE_HOME=str(self.tmp / "state"), REVISH_FILES_ROOT=str(self.bare))

        def chmod(letters, path=f):
            return subprocess.run([str(FILES), "--chmod", letters, str(path)], env=env, capture_output=True, timeout=30).returncode

        self.assertEqual(chmod("rwxr-x---"), 0)
        self.assertEqual(oct(f.stat().st_mode & 0o777), "0o750")
        self.assertEqual(self.run_files("--properties", f)["permissions"], "rwxr-x---")
        for bad in ("rwx", "rwxrwxrwxr", "abcdefghi", "wrxr-x---"):
            self.assertNotEqual(chmod(bad), 0, bad)
            self.assertEqual(oct(f.stat().st_mode & 0o777), "0o750", bad)
        target = self.here / "target"
        target.write_text("t")
        target.chmod(0o600)
        (self.here / "link").symlink_to(target)
        self.assertNotEqual(chmod("rwxrwxrwx", self.here / "link"), 0)   # a link's target is not changed through the link
        self.assertEqual(oct(target.stat().st_mode & 0o777), "0o600")


class Drives(Base):
    """Drives that are there but not mounted, and mounting one: against stand-ins for lsblk and udisksctl, which only
    write down what they were asked. No real drive is touched."""

    def setUp(self):
        super().setUp()
        self.bin = self.tmp / "bin"
        self.bin.mkdir()
        self.log = self.tmp / "drives.log"
        self.usb = self.tmp / "media/USB STICK"
        self.usb.mkdir(parents=True)
        lsblk = {"blockdevices": [
            {"path": "/dev/fake0", "label": None, "size": "500G", "mountpoint": None, "type": "disk", "fstype": None, "children": [
                {"path": "/dev/fake0p1", "label": "ROOT", "size": "400G", "mountpoint": "/", "type": "part", "fstype": "btrfs"},
                {"path": "/dev/fake0p2", "label": None, "size": "16G", "mountpoint": None, "type": "part", "fstype": "swap"},
                {"path": "/dev/fake0p3", "label": "DATA", "size": "84G", "mountpoint": None, "type": "part", "fstype": "ext4"}]},
            {"path": "/dev/fake1", "label": None, "size": "32G", "mountpoint": None, "type": "disk", "fstype": None, "children": [
                {"path": "/dev/fake1p1", "label": None, "size": "32G", "mountpoint": None, "type": "part", "fstype": "vfat"}]},
            {"path": "/dev/fake2", "label": None, "size": "1T", "mountpoint": None, "type": "disk", "fstype": "crypto_LUKS"}]}
        (self.bin / "lsblk").write_text("#!/bin/sh\ncat <<'EOF'\n" + json.dumps(lsblk) + "\nEOF\n")
        (self.bin / "udisksctl").write_text(f'#!/bin/sh\necho "$@" >> "{self.log}"\n'
                                            f'case "$1 $3" in "mount /dev/fake1p1") echo "Mounted /dev/fake1p1 at {self.usb}" ;; '
                                            '"mount /dev/fake0p3") echo "Error mounting /dev/fake0p3: Not authorized to perform operation"; exit 1 ;; esac\n')
        for tool in ("lsblk", "udisksctl"):
            (self.bin / tool).chmod(0o755)
        self.extra = {"PATH": f"{self.bin}:{os.environ['PATH']}"}

    def test_what_is_not_mounted_is_listed_among_the_devices(self):
        places = [(p["label"], p["path"]) for p in self.dump(self.here, **self.extra)["places"]]
        self.assertIn(("DATA", "mount:///dev/fake0p3"), places)
        self.assertIn(("32G drive", "mount:///dev/fake1p1"), places)      # no label: its size
        paths = [p for _, p in places]
        for never in ("mount:///dev/fake0p2", "mount:///dev/fake0p1", "mount:///dev/fake2", "mount:///dev/fake0", "mount:///dev/fake1"):
            self.assertNotIn(never, paths)                              # swap, what is mounted, what is locked, whole disks with partitions

    def test_mounting_goes_there_and_a_refusal_is_said(self):
        state = self.dump(self.here, "--mount", "/dev/fake1p1", **self.extra)
        self.assertEqual(self.log.read_text().splitlines(), ["mount -b /dev/fake1p1 --no-user-interaction"])   # as you, no password asked
        self.assertEqual(state["path"], str(self.usb))
        state = self.dump(self.here, "--mount", "/dev/fake0p3", **self.extra)
        self.assertEqual(state["path"], str(self.here))
        self.assertIn("Could not mount /dev/fake0p3", state["status"])
        self.assertIn("Not authorized", state["status"])

    def test_only_a_drives_own_mount_point_can_be_unmounted(self):
        for where in (self.here, self.tmp, Path("/")):
            state = self.dump(self.here, "--eject", where, **self.extra)
            self.assertIn("not a drive that can be unmounted", state["status"])
        self.assertFalse(self.log.exists())                        # nothing was asked of udisksctl


class DrivesTheSystemMounts(Base):
    """A drive the system mounts by itself on first use leaves a mount point of type autofs behind when it is
    unmounted, and anything that looks under it has the system mount the drive again: also a drive that was just
    unmounted or is being powered off. So INDEX reads what is mounted from the kernel's table (here a made-up one) and
    never from the paths. lsblk, udisksctl and the helper that wakes a drive are stand-ins; no real drive is touched."""

    def setUp(self):
        super().setUp()
        self.bin = self.tmp / "bin"
        self.bin.mkdir()
        self.log = self.tmp / "drives.log"
        self.table = self.tmp / "mountinfo"
        self.fstab = self.tmp / "fstab"
        self.adata = self.tmp / "mnt/adata"                        # plugged in, not mounted; the folder does not even exist
        self.lexar = self.tmp / "mnt/lexar"                        # not plugged in
        self.usb = self.tmp / "mnt/usb"                            # mounted
        (self.usb / "sub").mkdir(parents=True)
        self.root_line = "1 0 0:1 / / rw - btrfs /dev/fake0p1 rw\n"
        self.asleep = "".join(f"3{i} 1 0:4{i} / {m} rw - autofs systemd-1 rw\n" for i, m in enumerate((self.adata, self.lexar, self.usb)))
        self.usb_line = f"40 32 8:17 / {self.usb} rw - btrfs /dev/fake3p1 rw\n"
        self.table.write_text(self.root_line + self.asleep + self.usb_line)
        self.fstab.write_text(f"# made up\nUUID=AAAA-1 {self.adata} btrfs nofail,x-systemd.automount 0 0\n"
                              f"UUID=GONE-2 {self.lexar} btrfs nofail,x-systemd.automount 0 0\nUUID=CCCC-3 {self.usb} btrfs nofail,x-systemd.automount 0 0\n")
        lsblk = {"blockdevices": [
            {"path": "/dev/fake1p1", "label": "adata", "size": "1T", "mountpoint": None, "type": "part", "fstype": "btrfs", "uuid": "AAAA-1"},
            {"path": "/dev/fake3p1", "label": "usb", "size": "64G", "mountpoint": str(self.usb), "type": "part", "fstype": "btrfs", "uuid": "CCCC-3"}]}
        (self.bin / "lsblk").write_text("#!/bin/sh\ncat <<'EOF'\n" + json.dumps(lsblk) + "\nEOF\n")
        # unmounting leaves the autofs point; the folder under it is taken away, as a look at it would bring the drive back
        (self.bin / "udisksctl").write_text(f'#!/bin/sh\necho "$@" >> "{self.log}"\n'
                                            f'if [ "$1" = unmount ]; then mv "{self.usb}" "{self.tmp}/gone"; printf \'%s\' "{self.root_line}{self.asleep}" > "{self.table}"; echo "Unmounted $3."; fi\n')
        # waking: the system mounts it, so the table says so and the folder is there
        (self.bin / "wake").write_text(f'#!/bin/sh\necho "wake $1" >> "{self.log}"\nmkdir -p "$1/films"\n'
                                       f'echo "41 30 8:33 / $1 rw - btrfs /dev/fake1p1 rw" >> "{self.table}"\n')
        for tool in ("lsblk", "udisksctl", "wake"):
            (self.bin / tool).chmod(0o755)
        self.dev = self.tmp / "by-uuid"                             # the drives the system knows, as udev names them
        self.dev.mkdir()
        (self.dev / "AAAA-1").symlink_to("/dev/fake1p1")
        (self.dev / "CCCC-3").symlink_to("/dev/fake3p1")
        self.extra = {"PATH": f"{self.bin}:{os.environ['PATH']}", "REVISH_FILES_MOUNTINFO": str(self.table), "REVISH_FILES_FSTAB": str(self.fstab),
                      "REVISH_FILES_WAKE": str(self.bin / "wake"), "REVISH_FILES_DEVDIR": str(self.dev)}

    def places(self, state):
        return [(p["label"], p["path"]) for p in state["places"]]

    def test_a_place_that_is_not_mounted_is_shown_so_without_being_looked_at(self):
        self.prefs.parent.mkdir(parents=True)
        pin = self.adata / "films/old"
        self.prefs.write_text(json.dumps({"places": [str(self.tmp), str(pin)], "tabs": [str(self.adata / "a"), str(self.adata / "b")],
                                          "recent": [{"path": str(self.adata / "a/x.txt"), "at": 1}]}))
        state = self.dump(**self.extra)
        places = self.places(state)
        self.assertIn(("adata", f"wake://{self.adata}"), places)   # plugged in: a click mounts it
        self.assertFalse([p for p in places if "lexar" in p[0] or str(self.lexar) in p[1]])   # its drive is nowhere: no row at all, and nothing tried
        self.assertIn(("usb", str(self.usb)), places)
        marks = {p["path"]: p.get("eject", False) for p in state["places"]}
        self.assertTrue(marks[str(self.usb)])                       # a mounted drive carries the mark that unmounts it
        self.assertEqual([path for path, on in marks.items() if on], [str(self.usb)])   # nothing else does: not the system, not a sleeping drive
        self.assertNotIn("mount:///dev/fake1p1", [p for _, p in places])   # the same drive is not listed twice
        self.assertIn(("old", str(pin)), places)                    # kept in Places though it cannot be seen: nobody asked whether it exists
        self.assertEqual(state["path"], str(self.tmp))              # the tabs of last time are not gone back to
        self.assertEqual(len(state["tabs"]), 1)
        self.assertFalse(self.adata.exists())
        self.assertFalse(self.log.exists())                         # nothing was woken, nothing asked of udisksctl

    def test_a_folder_on_a_drive_that_is_not_mounted_is_not_gone_to(self):
        state = self.dump(self.adata / "films", **self.extra)
        self.assertEqual(state["path"], str(self.tmp))
        state = self.dump(self.here, "--split", self.adata, **self.extra)
        self.assertEqual(state["panes"], [str(self.here), str(self.here)])
        self.assertEqual(self.run_files("--complete", str(self.adata) + "/", **self.extra), [])   # nor does typing its path wake it
        self.assertFalse(self.log.exists())

    def test_a_click_on_it_has_the_system_mount_it_and_goes_there(self):
        state = self.dump(self.here, "--mount", f"wake://{self.adata}", **self.extra)
        self.assertEqual(self.log.read_text().splitlines(), [f"wake {self.adata}"])
        self.assertEqual(state["path"], str(self.adata))
        self.assertEqual([e["name"] for e in state["entries"]], ["films"])
        self.assertIn(("adata", str(self.adata)), self.places(state))   # a drive like any other now

    def test_unmounting_leaves_the_drive_first_and_only_unmounts(self):
        self.prefs.parent.mkdir(parents=True)
        self.prefs.write_text(json.dumps({"places": [str(self.tmp)]}))
        state = self.dump(self.usb, "--split", self.usb / "sub", "--unmount", self.usb, **self.extra)
        self.assertEqual(self.log.read_text().splitlines(), ["unmount -b /dev/fake3p1 --no-user-interaction"])   # no powering off
        self.assertEqual(state["panes"], [str(self.tmp), str(self.tmp)])   # both panes are out of it
        self.assertIn("comes back when it is opened", state["status"])
        self.assertIn(("usb", f"wake://{self.usb}"), self.places(state))   # not mounted, still plugged in
        self.assertFalse(self.usb.exists())                         # and nobody looked: the folder was not made again

    def test_removing_safely_is_unmounting_and_then_powering_off(self):
        state = self.dump(self.usb, "--eject", self.usb, **self.extra)
        self.assertEqual(self.log.read_text().splitlines(), ["unmount -b /dev/fake3p1 --no-user-interaction", "power-off -b /dev/fake3p1 --no-user-interaction"])
        self.assertEqual(state["path"], str(self.tmp))
        self.assertIn("powered off", state["status"])

    def test_a_drive_plugged_in_or_taken_out_while_the_window_is_open_shows_by_itself(self):
        (self.bin / "lsblk").write_text("#!/bin/sh\nsleep 30\n")    # a drive on its way out can keep lsblk busy: the list does not wait for it
        self.assertNotIn(f"wake://{self.lexar}", [p for _, p in self.places(self.dump(self.here, "--close", **self.extra))])
        (self.bin / "lsblk").write_text("#!/bin/sh\necho '{}'\n")
        (self.tmp / "lexar-link").symlink_to("/dev/fake2p1")
        state = self.dump(self.here, "--outside", f"+{self.dev}/GONE-2", **self.extra)      # plugged in: the system names it
        self.assertIn(("lexar", f"wake://{self.lexar}"), self.places(state))
        state = self.dump(self.here, "--outside", f"-{self.dev}/AAAA-1", **self.extra)     # taken out: its row goes
        self.assertNotIn(f"wake://{self.adata}", [p for _, p in self.places(state)])
        self.assertFalse(self.log.exists())                         # seen, not mounted, not touched

    def test_a_drive_that_is_not_mounted_cannot_be_unmounted(self):
        state = self.dump(self.here, "--unmount", self.adata, **self.extra)
        self.assertIn("not a drive that can be unmounted", state["status"])
        self.assertFalse(self.log.exists())


class Wallpaper(Base):
    """Set as Wallpaper: the picture is made to fit the screen by cutting a copy, never by changing the original, and
    what would reach the shell is written down by a stand-in for scripts/index-wallpaper.sh."""

    def setUp(self):
        super().setUp()
        (self.bare / "scripts").mkdir()
        self.log = self.tmp / "wall.log"
        (self.bare / "scripts/index-wallpaper.sh").write_text(f'#!/bin/sh\necho "$1" >> "{self.log}"\necho "Wallpaper set: $(basename -- "$1")"\n')
        self.screen = {"REVISH_FILES_SCREEN": "1920x1080"}
        self.copies = self.tmp / "data/revish/wallpapers"

    def picture(self, name, size):
        from PIL import Image
        img = Image.new("RGB", size, (20, 20, 20))
        img.paste((250, 250, 250), (0, 0, size[0], size[1] // 3))      # the upper third is light
        img.save(self.here / name)
        return self.here / name

    def set(self, pic):
        from PIL import Image
        before = pic.read_bytes()
        state = self.do("wallpaper", pic, **self.screen)
        self.assertEqual(pic.read_bytes(), before)                  # the original is as it was
        sent = Path(self.log.read_text().splitlines()[-1])
        with Image.open(sent) as opened:
            return state, sent, opened.copy()

    def test_a_picture_of_another_shape_is_cut_to_the_screens(self):
        state, sent, img = self.set(self.picture("old photo.png", (4000, 3000)))       # 4:3, larger than the screen
        self.assertEqual(sent, self.copies / "old photo-1920x1080.png")
        self.assertEqual(img.size, (1920, 1080))
        self.assertIn("cut to fit", state["status"])
        state, sent, img = self.set(self.picture("small.jpg", (800, 600)))             # smaller: cut, never made larger
        self.assertEqual((sent.name, img.size), ("small-800x450.jpg", (800, 450)))
        state, sent, img = self.set(self.picture("tall.png", (1080, 1920)))            # 9:16 on a wide screen: from its upper part
        self.assertEqual(img.size, (1080, 608))
        self.assertEqual(sent.name, "tall-1080x608.png")
        self.assertGreater(img.getpixel((540, 100))[0], 200)        # cut from 437 down: the light third still shows on top
        self.assertLess(img.getpixel((540, 400))[0], 60)

    def test_a_picture_of_the_screens_shape_is_set_as_it_is(self):
        pic = self.picture("fits.png", (3840, 2160))
        state, sent, img = self.set(pic)
        self.assertEqual(sent, pic)
        self.assertFalse(self.copies.exists())
        self.assertEqual(state["status"], "Wallpaper set: fits.png")
        pic = self.picture("nearly.png", (1900, 1080))              # within 2 %: not worth a copy
        self.assertEqual(self.set(pic)[1], pic)
        pic = self.picture("a, b.png", (1920, 1080))                # a comma cannot be handed to the shell: a copy without one
        self.assertEqual(self.set(pic)[1], self.copies / "a_ b-1920x1080.png")

    def test_only_a_picture_is_offered_it(self):
        pic = self.picture("p.png", (640, 480))
        (self.here / "notes.txt").write_text("x")
        (self.here / "broken.png").write_bytes(b"not a picture")
        (self.here / "dir.png").mkdir()
        self.assertIn("wallpaper", [a["id"] for a in self.run_files(self.here, "--list-actions", pic)["actions"]])   # in the menu itself, not under More
        for other in ("notes.txt", "dir.png"):
            self.assertNotIn("wallpaper", self.offered(self.here / other))
        self.assertNotIn("wallpaper", self.offered(pic, self.here / "notes.txt"))
        out = self.run_files(self.here, "--action", "wallpaper", self.here / "broken.png", **self.screen)
        self.assertIn("Could not read broken.png", out["state"]["status"])           # said, and nothing is handed over
        self.assertFalse(self.log.exists())


class Dragging(Base):
    """Files dragged out of INDEX carry file URLs (what other programs read) and INDEX's own mark; the icon view
    starts a drag too. A drop moves what stays on its drive and copies what crosses to another one, or comes from
    another program; Shift always moves, Ctrl always copies. These are real pointer and drop events on the views."""

    def setUp(self):
        super().setUp()
        for n in ("a.txt", "b.txt"):
            (self.here / n).write_text(n)
        (self.here / "box").mkdir()

    def test_a_drag_from_the_list_and_from_the_icons_carries_the_files(self):
        for view in ("list", "icons"):
            out = self.run_files(self.here, "--view", view, "--drag-for-test", "a.txt")
            self.assertTrue(out["started"], view)
            self.assertEqual(out["urls"], [(self.here / "a.txt").as_uri()])
            self.assertIn("text/uri-list", out["formats"])
            self.assertIn("application/x-revish-index-files", out["formats"])
            self.assertEqual(out["picture"], 64)
        out = self.run_files(self.here, "--drag-for-test", "a.txt", "b.txt")
        self.assertEqual(sorted(out["urls"]), sorted((self.here / n).as_uri() for n in ("a.txt", "b.txt")))

    def test_a_drag_from_search_results_carries_files_and_from_the_trash_nothing(self):
        out = self.run_files(self.here, "--search", "a.txt", "--drag-for-test", "a.txt")
        self.assertEqual(out["urls"], [(self.here / "a.txt").as_uri()])
        trash = self.tmp / "data/Trash"
        (trash / "files").mkdir(parents=True)
        (trash / "info").mkdir()
        (trash / "files/gone.txt").write_text("x")
        (trash / "info/gone.txt.trashinfo").write_text(f"[Trash Info]\nPath={self.here}/gone.txt\nDeletionDate=2026-12-10T10:00:00\n")
        out = self.run_files("trash:///", "--drag-for-test", str(trash / "files/gone.txt"))
        self.assertFalse(out["started"])                            # what is in the Trash is restored, not dragged away

    def drop(self, onto, mods, *files):
        return self.run_files(self.here, "--drop-for-test", onto, mods, *files)

    def test_on_the_same_drive_a_drop_moves(self):
        out = self.drop("box", "none", self.here / "a.txt")
        self.assertEqual((out["offered"], out["did"], out["told"]), ("move", "move", "copy"))   # the source is never told to delete
        self.assertTrue((self.here / "box/a.txt").exists())
        self.assertFalse((self.here / "a.txt").exists())

    def test_ctrl_copies_and_shift_moves(self):
        out = self.drop("box", "ctrl", self.here / "a.txt")
        self.assertEqual(out["did"], "copy")
        self.assertTrue((self.here / "a.txt").exists() and (self.here / "box/a.txt").exists())
        out = self.drop("box", "shift", self.here / "b.txt")
        self.assertEqual(out["did"], "move")
        self.assertFalse((self.here / "b.txt").exists())

    def test_from_another_program_a_drop_copies_unless_shift(self):
        other = self.tmp / "elsewhere"
        other.mkdir()
        (other / "c.txt").write_text("c")
        (other / "d.txt").write_text("d")
        out = self.drop("", "external", other / "c.txt")
        self.assertEqual(out["did"], "copy")
        self.assertTrue((other / "c.txt").exists() and (self.here / "c.txt").exists())
        out = self.drop("", "shift", other / "d.txt")
        self.assertEqual(out["did"], "move")
        self.assertFalse((other / "d.txt").exists())

    def test_to_another_drive_a_drop_copies(self):
        shm = Path("/dev/shm")
        if not shm.is_dir() or os.stat(shm).st_dev == os.stat(self.tmp).st_dev:
            self.skipTest("no second filesystem to drop onto")
        far = Path(tempfile.mkdtemp(dir=shm))
        self.addCleanup(shutil.rmtree, far, True)
        (far / "e.txt").write_text("e")
        out = self.drop("", "none", far / "e.txt")
        self.assertEqual(out["did"], "copy")
        self.assertTrue((far / "e.txt").exists() and (self.here / "e.txt").exists())

    def test_a_drop_where_the_files_already_are_does_nothing(self):
        out = self.drop("", "none", self.here / "a.txt")
        self.assertTrue((self.here / "a.txt").exists())
        self.assertEqual(sorted(e["name"] for e in out["state"]["entries"]), ["a.txt", "b.txt", "box"])


class RavensDrive(Base):
    """RAVEN's drive in INDEX: the folders kept on your computers among the places with how each stands, offers taken
    or refused, a folder shared from its right click. scripts/raven-sync.sh is a stand-in that writes down what it
    was asked and answers from a file (the real one is tests/test_raven_sync.py)."""

    def setUp(self):
        super().setUp()
        (self.bare / "scripts").mkdir()
        self.log = self.tmp / "sync.log"
        self.answer = self.tmp / "state.json"
        (self.bare / "scripts/raven-sync.sh").write_text(
            f'#!/bin/sh\nif [ "$1" = state ]; then cat "{self.answer}"; exit 0; fi\necho "$*" >> "{self.log}"\necho "ok $1"\n')
        self.docs = self.here / "Docs"
        self.docs.mkdir()
        (self.here / "Music").mkdir()
        self.laptop, self.phone = "LAPTOP1-" + "A" * 7, "PHONE22-" + "B" * 7
        self.set_state(folders=[{"id": "abcde-12345", "label": "Docs", "path": str(self.docs), "state": "syncing", "done": 40,
                                 "error": "", "conflicts": 0, "devices": [self.laptop, self.phone]}],
                       offers=[{"folder": "fffff-00000", "device": self.laptop, "label": "Photos", "at": ""}])

    def set_state(self, folders=(), offers=(), asking=(), running=True):
        self.answer.write_text(json.dumps({"running": running, "id": "ME", "folders": list(folders), "offers": list(offers), "asking": list(asking),
                                           "devices": [{"id": self.laptop, "name": "laptop", "connected": True},
                                                       {"id": self.phone, "name": "phone", "connected": False}]}))

    def asked(self):
        return self.log.read_text().splitlines() if self.log.exists() else []

    def test_the_drive_is_among_the_places_with_how_each_folder_stands(self):
        places = {p["label"]: p for p in self.dump(self.here)["places"]}
        self.assertIn("Docs  · 40 %", places)
        self.assertEqual(places["Docs  · 40 %"]["path"], str(self.docs))
        self.assertIn("Syncing, 40 % there with laptop; away: phone", places["Docs  · 40 %"]["tip"])
        self.assertEqual(places["Photos, from laptop"]["path"], f"driveoffer://fffff-00000/{self.laptop}")
        self.set_state(running=False)
        self.assertFalse(any("Photos" in label for label in (p["label"] for p in self.dump(self.here)["places"])))

    def test_conflicts_and_an_unknown_device_asking_are_said(self):
        self.set_state(folders=[{"id": "abcde-12345", "label": "Docs", "path": str(self.docs), "state": "idle", "done": 100,
                                 "error": "", "conflicts": 2, "devices": [self.laptop]}],
                       asking=[{"id": "STRANGE-" + "C" * 7, "name": "pixel", "address": ""}])
        places = {p["label"]: p for p in self.dump(self.here)["places"]}
        self.assertIn("2 files changed on two computers at once", places["Docs  · ⚠ 2"]["tip"])
        self.assertIn("pixel asks to join", places)

    def test_a_folder_is_shared_from_its_right_click_with_the_computers_ticked(self):
        offered = self.offered(self.here / "Music")
        self.assertIn("drive-share", offered)
        self.assertNotIn("drive-stop", offered)
        self.do("drive-share", self.here / "Music", REVISH_FILES_DRIVE_WITH="phone")
        self.assertEqual(self.asked(), [f"share {self.here / 'Music'} {self.phone}"])

    def test_a_folder_on_the_drive_gains_computers_or_leaves_it(self):
        self.set_state(folders=[{"id": "abcde-12345", "label": "Docs", "path": str(self.docs), "state": "idle", "done": 100,
                                 "error": "", "conflicts": 0, "devices": [self.laptop]}])
        acts = {a["id"]: a["label"] for a in self.run_files(self.here, "--list-actions", self.docs)["all"]}
        self.assertEqual(acts["drive-share"], "Share with More Computers…")
        self.do("drive-share", self.docs, REVISH_FILES_DRIVE_WITH="phone,laptop")      # the laptop has it already: only the phone
        self.assertEqual(self.asked(), [f"with abcde-12345 {self.phone}"])
        self.do("drive-stop", self.docs)                            # asked first: not without a yes
        self.assertEqual(len(self.asked()), 1)
        self.do("drive-stop", self.docs, REVISH_FILES_ANSWER="Stop")
        self.assertEqual(self.asked()[-1], "unshare abcde-12345")

    def test_files_and_places_that_are_not_folders_get_nothing_of_it(self):
        (self.here / "a.txt").write_text("a")
        self.assertNotIn("drive-share", self.offered(self.here / "a.txt"))
        self.assertNotIn("drive-share", self.offered(self.docs, self.here / "Music"))
        self.set_state(running=False)
        self.assertNotIn("drive-share", self.offered(self.here / "Music"))


class Chooser(Base):
    """INDEX as the shell's file chooser (--choose file|picture|folder): what it lists, what CHOOSE prints, that
    cancelling prints nothing (exit 1), and that your own tabs are left as they were."""

    def setUp(self):
        super().setUp()
        from PIL import Image
        Image.new("RGB", (64, 48), (200, 30, 30)).save(self.here / "me.png")
        Image.new("RGB", (32, 32), (30, 200, 30)).save(self.here / "Cat.JPG")
        (self.here / "notes.txt").write_text("x")
        (self.here / "album").mkdir()
        (self.here / "fake.png").mkdir()                            # a folder with a picture's name is still a folder

    def choose(self, *args, **extra):
        env = dict(os.environ, QT_QPA_PLATFORM="offscreen", REVISH_FILES_DRIVES="", HOME=str(self.tmp), XDG_DATA_HOME=str(self.tmp / "data"),
                   XDG_CONFIG_HOME=str(self.tmp / "config"), XDG_STATE_HOME=str(self.tmp / "state"), XDG_CACHE_HOME=str(self.tmp / "cache"),
                   REVISH_FILES_ROOT=str(self.bare), REVISH_FILES_GVFS=str(self.tmp / "no-servers"), **extra)
        r = subprocess.run([str(FILES), *map(str, args)], env=env, capture_output=True, text=True, timeout=60)
        return r.returncode, r.stdout

    def test_a_picture_chooser_lists_pictures_and_folders_as_icons(self):
        state = self.dump(self.here, "--choose", "picture", "--title", "Your picture")
        self.assertEqual(sorted(e["name"] for e in state["entries"]), ["Cat.JPG", "album", "fake.png", "me.png"])
        self.assertEqual(state["view"], "icons")
        self.assertEqual(state["title"], "here — Your picture")

    def test_choose_prints_the_picture_and_cancel_prints_nothing(self):
        self.assertEqual(self.choose(self.here, "--choose", "picture", "--choose-for-test", "me.png"), (0, f"{self.here / 'me.png'}\n"))
        self.assertEqual(self.choose(self.here, "--choose", "picture", "--choose-for-test", "-"), (1, ""))
        self.assertEqual(self.choose(self.here, "--choose", "picture", "--choose-for-test", "album"), (1, ""))      # a folder is gone into, not chosen
        self.assertEqual(self.choose(self.here, "--choose", "picture", "--choose-for-test", ""), (1, ""))

    def test_a_file_chooser_takes_any_file_a_folder_chooser_a_folder(self):
        state = self.dump(self.here, "--choose", "file")
        self.assertIn("notes.txt", [e["name"] for e in state["entries"]])
        self.assertEqual(self.choose(self.here, "--choose", "file", "--choose-for-test", "notes.txt")[1].strip(), str(self.here / "notes.txt"))
        state = self.dump(self.here, "--choose", "folder")
        self.assertEqual(sorted(e["name"] for e in state["entries"]), ["album", "fake.png"])
        self.assertEqual(self.choose(self.here, "--choose", "folder", "--choose-for-test", "album")[1].strip(), str(self.here / "album"))
        self.assertEqual(self.choose(self.here, "--choose", "folder", "--choose-for-test", "")[1].strip(), str(self.here))   # none selected: the one shown

    def test_closing_the_chooser_chooses_nothing_and_keeps_your_tabs(self):
        self.prefs.parent.mkdir(parents=True)
        self.prefs.write_text(json.dumps({"tabs": [str(self.here), str(self.here / "album")], "tab": 1}))
        code, out = self.choose(self.here, "--choose", "picture", "--quit-after", "300")
        self.assertEqual((code, out), (1, ""))
        self.assertEqual(json.loads(self.prefs.read_text())["tabs"], [str(self.here), str(self.here / "album")])


class Headings(Base):
    """A click on a heading of the list orders by it; a second click turns the order round; the heading says which."""

    def setUp(self):
        super().setUp()
        (self.here / "dir").mkdir()
        (self.here / "big.txt").write_text("aaaa")
        (self.here / "small.md").write_text("a")
        os.utime(self.here / "big.txt", (1_000_000, 1_000_000))

    def clicked(self, *columns):
        state = self.dump(self.here, "--view", "list", "--click-header", *columns)
        return state["sort"], state["header"], [e["name"] for e in state["entries"]]

    def test_a_click_orders_by_that_column_and_a_second_turns_it_round(self):
        self.assertEqual(self.clicked(1), ("size", ["Name", "Size  ↑", "Modified", "Type"], ["dir", "small.md", "big.txt"]))
        self.assertEqual(self.clicked(1), ("size down", ["Name", "Size  ↓", "Modified", "Type"], ["dir", "big.txt", "small.md"]))   # kept, and turned
        self.assertEqual(self.clicked(2)[:2], ("date", ["Name", "Size", "Modified  ↑", "Type"]))
        self.assertEqual(self.clicked(2, 2, 2)[2][-1], "big.txt")   # three more clicks: downwards, the oldest last
        self.assertEqual(self.clicked(3)[0], "type")
        self.assertEqual(self.clicked(0, 0), ("name down", ["Name  ↓", "Size", "Modified", "Type"], ["dir", "small.md", "big.txt"]))

    def test_the_headings_still_answer_after_other_lists_were_shown(self):
        state = self.dump("recent:///", "--view", "list")           # Recent keeps its own order
        self.assertEqual(state["path"], "recent:///")
        self.assertEqual(self.clicked(1)[0], "size")


class QueuePanel(Base):
    """The queue's rows, one of every kind a job can be in (made up, with no work behind them): what each says and
    offers, and that long names and many jobs do not take the window."""

    def rows(self, many=11, *more):
        return self.dump(self.here, "--queue-demo", many, *more)["queuePanel"]

    def test_every_state_says_what_it_is_and_offers_what_fits(self):
        panel = self.rows()
        by = {r["mark"]: r for r in panel["list"]}
        offers = {r["title"].split(" to ")[0]: r["offers"] for r in panel["list"]}
        marks = [r["mark"] for r in panel["list"]]
        self.assertEqual(marks, ["working", "pause", "question", "clock", "hold", "check", "alert", "alert", "stopped", "working", "working"])
        self.assertEqual(panel["list"][0]["offers"], ["Pause", "Cancel"])
        self.assertEqual(panel["list"][1]["offers"], ["Go on", "Cancel"])
        self.assertEqual(panel["list"][2]["offers"], ["Cancel"])                        # asking: only the answer or a cancel moves it
        self.assertEqual(by["hold"]["offers"], ["Run this now", "Remove: it will not be done"])
        self.assertEqual(by["check"]["offers"], ["Take this off the list"])
        self.assertEqual(panel["list"][6]["offers"], ["What went wrong, and what was left out", "Take this off the list"])   # done, but some left out
        self.assertEqual(panel["list"][7]["offers"][0], "What went wrong, and what was left out")
        self.assertNotIn("\n", panel["list"][7]["detail"])           # a message of two lines is one line in the row
        self.assertEqual((panel["list"][0]["share"], panel["list"][1]["share"], panel["list"][2]["share"]), ("39 %", "33 %", "0 %"))
        self.assertEqual((panel["list"][9]["share"], panel["list"][9]["barAt"]), ("", -1))   # nothing measured: a busy bar and no made-up share
        self.assertEqual((panel["list"][10]["share"], panel["list"][10]["barAt"]), ("100 %", 1))   # more written than was counted: never past the end
        for r in panel["list"]:
            self.assertEqual(r["bar"], r["mark"] in ("working", "pause", "question", "clock"), r["title"])
            self.assertTrue(r["detail"], r["title"])                # never an empty second line
        self.assertTrue(panel["clear"])
        self.assertIn("1 waiting for you", panel["head"])

    def test_long_names_and_many_jobs_do_not_take_the_window(self):
        few, many = self.rows(2), self.rows(60)
        self.assertEqual(few["window"], many["window"])             # a name of 250 letters widens nothing
        self.assertEqual(many["rows"], 60)
        self.assertLess(many["height"], many["window"][1] // 2)     # sixty jobs: the files keep more than half of the window
        self.assertGreater(many["height"], few["height"])
        self.assertLessEqual(max(r["width"] for r in many["list"]), many["window"][0])
        self.assertFalse(self.rows(1)["clear"])                     # nothing finished: nothing to clear

    def test_a_job_that_ended_while_you_were_away_is_said_by_the_desktop(self):
        bin_dir = self.tmp / "bin"
        bin_dir.mkdir()
        log = self.tmp / "notes.log"
        (bin_dir / "notify-send").write_text(f'#!/bin/sh\n{{ for a in "$@"; do printf "[%s]" "$a"; done; echo; }} >> "{log}"\n')
        (bin_dir / "notify-send").chmod(0o755)
        src = self.tmp / "src"
        src.mkdir()
        (src / "a.txt").write_text("a")
        path = {"PATH": f"{bin_dir}:{os.environ['PATH']}"}

        def said():
            for _ in range(100):                                    # the stand-in is started apart from the window
                if log.exists() and log.read_text().endswith("\n"):
                    break
                time.sleep(0.02)
            lines = log.read_text().splitlines() if log.exists() else []
            log.unlink(missing_ok=True)
            return lines

        self.dump(self.here, "--drop-on", "", src / "a.txt", REVISH_FILES_NOTIFY_AFTER="0", **path)
        self.assertEqual(said(), ["[-a][INDEX][-i][revish-files][-u][low][--][Copy a.txt to here][Done]"])
        self.dump(self.here, "--drop-on", "", src / "missing.txt", REVISH_FILES_NOTIFY_AFTER="600000", **path)
        lines = said()
        self.assertEqual(len(lines), 1)                             # it failed: said however short it was
        self.assertIn("[-u][normal][--][Copy missing.txt to here]", lines[0])
        (src / "b.txt").write_text("b")
        self.dump(self.here, "--drop-on", "", src / "b.txt", REVISH_FILES_NOTIFY_AFTER="600000", **path)
        self.dump(self.here, "--drop-on", "", src / "b.txt", **path)
        time.sleep(0.3)
        self.assertFalse(log.exists())                              # quick and well: nothing; and nothing ever from a window with no one at it

    def test_what_went_well_leaves_by_itself_and_what_did_not_stays(self):
        src = self.tmp / "src"
        src.mkdir()
        (src / "a.txt").write_text("a")
        state = self.dump(self.here, "--drop-on", "", src / "a.txt", "--tidy", 0)
        self.assertTrue((self.here / "a.txt").exists())
        self.assertEqual(state["queuePanel"]["rows"], 0)            # done and gone from the list
        self.assertEqual(state["undo"], "Copy a.txt to here")       # and still to be undone
        state = self.dump(self.here, "--drop-on", "", src / "missing.txt", "--tidy", 0)
        self.assertEqual(state["queuePanel"]["rows"], 1)            # what failed waits to be read


class AFoldersOwnView(Base):
    """A view chosen in a folder is that folder's and its subfolders' from then on; the others keep the usual one."""

    def setUp(self):
        super().setUp()
        self.pics = self.tmp / "Pictures"
        self.docs = self.tmp / "Documents"
        (self.pics / "2024/summer").mkdir(parents=True)
        self.docs.mkdir()

    def view(self, where, *more):
        return self.dump(where, *more)["view"]

    def test_a_chosen_view_stays_with_its_folder_and_goes_down_to_its_subfolders(self):
        self.assertEqual(self.view(self.pics, "--choose-view", "icons"), "icons")
        self.assertEqual(self.view(self.pics), "icons")                    # the next window
        self.assertEqual(self.view(self.pics / "2024/summer"), "icons")    # its subfolders, until one has its own
        self.assertEqual(self.view(self.docs), "list")                     # another folder: the usual view
        self.assertEqual(self.view(self.tmp), "list")                      # also the folder above
        self.assertEqual(self.view(self.pics / "2024", "--choose-view", "compact"), "compact")
        self.assertEqual(self.view(self.pics / "2024/summer"), "compact")
        self.assertEqual(self.view(self.pics), "icons")
        prefs = json.loads(self.prefs.read_text())
        self.assertEqual(prefs["views"], {str(self.pics): "icons", str(self.pics / "2024"): "compact"})
        self.assertEqual(prefs["view"], "list")                            # the usual view is not changed by it
        self.view(self.pics / "2024", "--choose-view", "icons")           # the same as above it again: nothing of its own is kept
        self.assertEqual(json.loads(self.prefs.read_text())["views"], {str(self.pics): "icons"})

    def test_each_pane_and_each_tab_shows_its_folders_view(self):
        self.view(self.pics, "--choose-view", "icons")
        state = self.dump(self.docs, "--split", self.pics)                 # left Documents (active), right Pictures
        self.assertEqual(state["view"], "list")
        state = self.dump(self.docs, "--split", self.pics, "--right")
        self.assertEqual(state["view"], "icons")
        self.prefs.write_text(json.dumps(dict(json.loads(self.prefs.read_text()), tabs=[str(self.pics), str(self.docs)])))
        state = self.dump()                                                # the tabs of last time, the first in front: opening the second did not change its view
        self.assertEqual((state["path"], state["view"]), (str(self.pics), "icons"))

    def test_one_view_everywhere_forgets_the_folders_own(self):
        self.view(self.pics, "--choose-view", "icons")
        self.assertEqual(self.view(self.docs, "--choose-view", "compact", "--choose-view", "everywhere"), "compact")
        prefs = json.loads(self.prefs.read_text())
        self.assertEqual((prefs["view"], prefs.get("views", {})), ("compact", {}))
        self.assertEqual(self.view(self.pics), "compact")
        self.assertEqual(self.view(self.pics, "--view", "list"), "list")   # asked for on the command line: that one, and nothing is remembered
        self.assertEqual(json.loads(self.prefs.read_text()).get("views", {}), {})


class Servers(Base):
    """Servers in the sidebar: connected by a stand-in for `gio mount` (which makes a folder where the real one would
    mount), remembered without any password, disconnected again. No network and no real mounter is touched; the
    password here is made up, and it must show up nowhere but on the stand-in's input."""

    SECRET = "made-up-pass-93"

    def setUp(self):
        super().setUp()
        self.bin = self.tmp / "bin"
        self.bin.mkdir()
        self.log = self.tmp / "gio.log"
        self.gvfs = self.tmp / "gvfs"
        self.gvfs.mkdir()
        # mount: "box" lets anyone in, "vault" wants a password on its input (any line; whether one came is written down, not which)
        (self.bin / "gio").write_text(f"""#!/bin/sh
echo "$*" >> "{self.log}"
uri=$2; [ "$2" = -u ] && uri=$3
rest=${{uri#*://}}; kind=${{uri%%://*}}; who=${{rest%%/*}}; host=${{who#*@}}; user=${{who%%@*}}; [ "$user" = "$who" ] && user=
name="$kind:host=$host"; [ -n "$user" ] && name="$name,user=$user"
if [ "$2" = -u ]; then rm -rf "{self.gvfs}/$name"; exit 0; fi
case $host in
    vault) IFS= read -r line || {{ echo "gio: $uri: Password required"; exit 2; }}
           echo "password given: $([ -n "$line" ] && echo yes || echo no)" >> "{self.log}"
           [ "$line" = "{self.SECRET}" ] || {{ echo "gio: $uri: Permission denied"; exit 2; }} ;;
    nowhere) echo "gio: $uri: Could not resolve host"; exit 2 ;;
esac
mkdir -p "{self.gvfs}/$name/docs"
""")
        (self.bin / "gio").chmod(0o755)
        self.extra = {"PATH": f"{self.bin}:{os.environ['PATH']}", "REVISH_FILES_GVFS": str(self.gvfs), "USER": "you"}

    def places(self, state):
        return [(p["label"], p["path"]) for p in state["places"]]

    def calls(self):
        lines = self.log.read_text().splitlines() if self.log.exists() else []
        self.log.unlink(missing_ok=True)
        return lines

    def test_a_server_is_connected_opened_remembered_and_disconnected(self):
        self.assertIn(("Add a Server…", "connect://"), self.places(self.dump(self.here, **self.extra)))
        state = self.dump(self.here, "--connect", "sftp://ada@box/docs", **self.extra)
        self.assertEqual(self.calls(), ["mount sftp://ada@box/docs"])
        top = self.gvfs / "sftp:host=box,user=ada"
        self.assertEqual(state["path"], str(top / "docs"))          # into the folder that was asked for
        row = [p for p in state["places"] if p["path"] == str(top)][0]
        self.assertEqual((row["label"], row.get("eject")), ("box (ada)", True))
        self.assertEqual(json.loads(self.prefs.read_text())["servers"], ["sftp://ada@box/docs"])
        state = self.dump(top / "docs", "--disconnect", top / "docs", **self.extra)
        self.assertEqual(self.calls(), ["mount -u sftp://ada@box/"])
        self.assertEqual(state["path"], str(self.tmp))              # out of it first
        self.assertIn(("box (ada)", "server://sftp://ada@box/docs"), self.places(state))   # remembered: a click connects again
        self.assertFalse(top.exists())

    def test_what_is_typed_is_understood_or_refused_without_trying(self):
        state = self.dump(self.here, "--connect", "ask", REVISH_FILES_ANSWER="ada@box", **self.extra)    # no kind typed: the usual one
        self.assertEqual(self.calls(), ["mount sftp://ada@box"])
        self.assertEqual(state["path"], str(self.gvfs / "sftp:host=box,user=ada"))
        for bad in ("file:///etc", "sftp://", "http://example.org", "not an address"):
            state = self.dump(self.here, "--connect", bad, **self.extra)
            self.assertIn("not a server's address", state["status"], bad)
        self.assertEqual(self.calls(), [])
        state = self.dump(self.here, "--connect", "sftp://nowhere/", **self.extra)
        self.assertIn("Could not connect to nowhere", state["status"])
        self.assertIn("Could not resolve host", state["status"])

    def test_a_password_goes_to_the_mounter_and_nowhere_else(self):
        state = self.dump(self.here, "--connect", "sftp://ada@vault/", **self.extra)           # nobody to ask: said, not connected
        self.assertIn("asks for a password", state["status"])
        self.assertEqual(self.calls(), ["mount sftp://ada@vault/"])
        r = subprocess.run([str(FILES), str(self.here), "--connect", "sftp://vault/", "--dump-json"], capture_output=True, text=True, timeout=60,
                           env=dict(os.environ, QT_QPA_PLATFORM="offscreen", REVISH_FILES_DRIVES="", HOME=str(self.tmp), XDG_DATA_HOME=str(self.tmp / "data"),
                                    XDG_CONFIG_HOME=str(self.tmp / "config"), XDG_STATE_HOME=str(self.tmp / "state"), XDG_CACHE_HOME=str(self.tmp / "cache"),
                                    REVISH_FILES_ROOT=str(self.bare), REVISH_FILES_PASSWORD=self.SECRET, **self.extra))
        self.assertEqual(r.returncode, 0, r.stderr)
        state = json.loads(r.stdout)
        self.assertEqual(state["path"], str(self.gvfs / "sftp:host=vault,user=you"))            # asked once, then in; your own name when none was typed
        self.assertEqual(self.calls(), ["mount sftp://vault/", "mount sftp://you@vault/", "password given: yes"])
        kept = self.prefs.read_text()
        for where in (r.stdout, r.stderr, kept):
            self.assertNotIn(self.SECRET, where)                    # not in the state, not in what it printed, not in the preferences
        state = self.dump(self.here, "--connect", f"sftp://ada:{self.SECRET}@vault/", **self.extra)   # typed into the address: used, and cut out of it
        self.assertEqual(state["path"], str(self.gvfs / "sftp:host=vault,user=ada"))
        self.assertEqual(self.calls(), ["mount sftp://ada@vault/", "password given: yes"])
        self.assertNotIn(self.SECRET, self.prefs.read_text())
        state = self.dump(self.here, "--connect", "sftp://bob@vault/", REVISH_FILES_PASSWORD="wrong", **self.extra)
        self.assertIn("the password was not taken", state["status"])
        self.assertNotIn("wrong", json.dumps(state))

    def test_a_copy_to_a_server_is_undone_there_not_fetched_into_the_trash(self):
        top = self.gvfs / "sftp:host=box"
        (top / "docs").mkdir(parents=True)
        src = self.tmp / "report.txt"
        src.write_text("r")
        out = self.run_files(top / "docs", "--drop-on", "", src, "--action", "undo", **self.extra)
        self.assertTrue(out["ran"])
        self.assertFalse((top / "docs/report.txt").exists())        # the copy is gone from the server
        self.assertTrue(src.exists())
        self.assertFalse((self.tmp / "data/Trash/files/report.txt").exists())

    def test_deleting_on_a_server_is_for_good_and_asked(self):
        top = self.gvfs / "sftp:host=box"
        (top / "docs").mkdir(parents=True)
        (top / "docs/a.txt").write_text("remote")
        self.do("trash", top / "docs/a.txt", where=top / "docs", **self.extra)                  # no answer: nothing happens
        self.assertTrue((top / "docs/a.txt").exists())
        self.assertFalse((self.tmp / "data/Trash/files/a.txt").exists())                        # never fetched into your Trash
        self.do("trash", top / "docs/a.txt", where=top / "docs", REVISH_FILES_ANSWER="Delete", **self.extra)
        self.assertFalse((top / "docs/a.txt").exists())
        self.assertFalse((self.tmp / "data/Trash/files/a.txt").exists())


class SlowPlaces(Base):
    """A folder that answers over a network is read beside the window (here a folder that is only said to be slow, with
    a reading made to take a while): it shows what it holds once it has come, nothing looks into its files, and what
    is done there still works."""

    def setUp(self):
        super().setUp()
        self.far = self.tmp / "far"
        (self.far / "sub/deep").mkdir(parents=True)
        (self.far / "notes.txt").write_text("words")
        (self.far / "looks-like.png").write_text("#!/bin/sh\n")      # a script by its content, a picture by its name
        (self.far / "bare").write_text("#!/bin/sh\n")
        self.extra = {"REVISH_FILES_SLOW": str(self.far), "REVISH_FILES_SLOW_MS": "250"}

    def test_it_is_listed_once_read_and_by_names_alone(self):
        state = self.dump(self.far, **self.extra)
        rows = {e["name"]: e for e in state["entries"]}
        self.assertEqual(sorted(rows), ["bare", "looks-like.png", "notes.txt", "sub"])
        self.assertEqual(state["empty"], "")                        # "Reading…" is gone
        near = {e["name"]: e for e in self.dump(self.far)["entries"]}
        self.assertEqual(sorted(near), sorted(rows))                # the same folder read the usual way holds the same

    def test_a_window_closed_before_the_folder_has_answered_ends_cleanly(self):
        env = dict(os.environ, QT_QPA_PLATFORM="offscreen", REVISH_FILES_DRIVES="", HOME=str(self.tmp), XDG_DATA_HOME=str(self.tmp / "data"),
                   XDG_CONFIG_HOME=str(self.tmp / "config"), XDG_CACHE_HOME=str(self.tmp / "cache"), REVISH_FILES_ROOT=str(self.bare),
                   REVISH_FILES_GVFS=str(self.tmp / "none"), REVISH_FILES_SLOW=str(self.far))
        for wait, quit_at in ((600, 50), (120, 100), (100, 100), (80, 100), (60, 100), (0, 30)):       # closed before, around and after the answer
            started = time.monotonic()
            r = subprocess.run([str(FILES), str(self.far), "--quit-after", str(quit_at)], env=dict(env, REVISH_FILES_SLOW_MS=str(wait)),
                               capture_output=True, text=True, timeout=30)
            self.assertEqual((r.returncode, r.stderr), (0, ""), (wait, quit_at))
            self.assertLess(time.monotonic() - started, 5)          # the window does not stay for the folder

    def test_what_is_done_there_shows_when_it_is_done(self):
        state = self.do("new-folder", where=self.far, REVISH_FILES_ANSWER="made here", **self.extra)
        self.assertTrue((self.far / "made here").is_dir())
        self.assertIn("made here", [e["name"] for e in state["entries"]])            # read again, and shown
        src = self.tmp / "src.txt"
        src.write_text("x")
        state = self.dump(self.far, "--drop-on", "", src, **self.extra)
        self.assertIn("src.txt", [e["name"] for e in state["entries"]])
        state = self.dump(self.here, "--split", self.far, "--right", **self.extra)     # in a pane beside a folder that is near
        self.assertIn("notes.txt", [e["name"] for e in state["entries"]])
        self.assertEqual(state["otherEntries"], [])


class TwoPanes(Base):
    def setUp(self):
        super().setUp()
        self.left, self.right = self.here / "left", self.here / "right"
        self.left.mkdir()
        self.right.mkdir()
        (self.left / "a.txt").write_text("a")
        (self.left / "b.txt").write_text("b")
        (self.right / "r.txt").write_text("r")

    def test_two_folders_side_by_side_each_its_own(self):
        state = self.dump(self.left)
        self.assertEqual((state["split"], state["panes"]), (False, [str(self.left)]))
        state = self.dump(self.left, "--split")                    # the second pane opens on the same folder
        self.assertEqual((state["split"], state["panes"], state["active"]), (True, [str(self.left), str(self.left)], 0))
        state = self.dump(self.left, "--split", self.right)
        self.assertEqual((state["panes"], state["active"], state["path"]), ([str(self.left), str(self.right)], 0, str(self.left)))
        self.assertEqual(([e["name"] for e in state["entries"]], state["otherEntries"]), (["a.txt", "b.txt"], ["r.txt"]))
        self.assertEqual([c["label"] for c in state["crumbs"]][-1], "left")           # the toolbar speaks for the active pane
        state = self.dump(self.left, "--split", self.right, "--right")
        self.assertEqual((state["active"], state["path"], state["title"]), (1, str(self.right), "right — INDEX"))
        self.assertEqual(([e["name"] for e in state["entries"]], state["otherEntries"]), (["r.txt"], ["a.txt", "b.txt"]))
        self.assertEqual([c["label"] for c in state["crumbs"]][-1], "right")

    def test_copy_and_move_to_the_other_pane_and_both_show_it(self):
        self.assertFalse({"copy-to-other", "move-to-other"} & set(self.offered(self.left / "a.txt", where=self.left)))   # one pane: no other
        out = self.run_files(self.left, "--split", self.right, "--action", "copy-to-other", self.left / "a.txt")
        state = out["state"]
        self.assertEqual((state["queue"][0]["kind"], state["queue"][0]["state"]), ("copy", "done"))
        self.assertEqual(((self.right / "a.txt").read_text(), (self.left / "a.txt").read_text()), ("a", "a"))
        self.assertEqual(state["otherEntries"], ["a.txt", "r.txt"])                   # the other pane was read again
        out = self.run_files(self.left, "--split", self.right, "--action", "move-to-other", self.left / "b.txt")
        state = out["state"]
        self.assertEqual(([e["name"] for e in state["entries"]], state["otherEntries"]), (["a.txt"], ["a.txt", "b.txt", "r.txt"]))
        self.assertFalse((self.left / "b.txt").exists())
        # the same name on the other side is never written over: with no one to answer, it is skipped
        (self.left / "r.txt").write_text("left's own r")
        out = self.run_files(self.left, "--split", self.right, "--action", "copy-to-other", self.left / "r.txt")
        self.assertEqual((out["state"]["queue"][0]["skipped"], (self.right / "r.txt").read_text()), (["r.txt"], "r"))

    def test_from_the_right_pane_the_other_is_the_left(self):
        out = self.run_files(self.left, "--split", self.right, "--right", "--action", "copy-to-other", self.right / "r.txt")
        self.assertEqual((self.left / "r.txt").read_text(), "r")
        self.assertEqual((out["state"]["active"], out["state"]["otherEntries"]), (1, ["a.txt", "b.txt", "r.txt"]))

    def test_what_is_done_in_a_pane_happens_in_its_folder(self):
        out = self.run_files(self.left, "--split", self.right, "--right", "--action", "new-folder", REVISH_FILES_ANSWER="made here")
        self.assertTrue((self.right / "made here").is_dir() and not (self.left / "made here").exists())
        state = self.dump(self.left, "--split", self.right, "--drop-on", "", self.left / "a.txt")      # dropped on the active (left) view: already there
        self.assertEqual((state["queue"], state["otherEntries"]), ([], ["made here", "r.txt"]))
        state = self.dump(self.left, "--split", self.right, "--right", "--drop-on", "", self.left / "a.txt")   # on the right view: copied into the right folder
        self.assertEqual((state["queue"][0]["kind"], (self.right / "a.txt").read_text()), ("copy", "a"))

    def test_the_split_is_remembered_and_can_be_closed(self):
        out = self.run_files(self.left, "--action", "split")
        self.assertEqual((out["state"]["split"], out["state"]["panes"]), (True, [str(self.left), str(self.left)]))
        self.assertTrue(json.loads(self.prefs.read_text())["split"])
        state = self.dump(self.left)                               # the next window comes up split
        self.assertTrue(state["split"])
        out = self.run_files(self.left, "--action", "split")       # again: one pane
        self.assertEqual((out["state"]["split"], out["state"]["panes"], out["state"]["active"]), (False, [str(self.left)], 0))
        self.assertFalse(json.loads(self.prefs.read_text())["split"])

    def test_views_sorting_and_tabs_with_two_panes(self):
        state = self.dump(self.left, "--split", self.right, "--view", "icons")
        self.assertEqual((state["view"], state["otherEntries"]), ("icons", ["r.txt"]))
        out = self.run_files(self.left, "--split", self.right, "--right", "--action", "new-tab")      # each pane has tabs of its own
        state = out["state"]
        self.assertEqual((state["active"], state["tabs"], state["panes"]), (1, [str(self.right), str(self.right)], [str(self.left), str(self.right)]))
        (self.right / "deeper").mkdir()
        out = self.run_files(self.left, "--split", self.right, "--right", "--action", "open-tab", self.right / "deeper")
        state = out["state"]
        self.assertEqual((state["tabs"], state["tab"], state["path"], state["panes"][0]), ([str(self.right), str(self.right / "deeper")], 1, str(self.right / "deeper"), str(self.left)))
        out = self.run_files(self.left, "--split", self.right, "--action", "open-tab", self.right)     # and the left one its own
        self.assertEqual((out["state"]["active"], out["state"]["tabs"]), (0, [str(self.here), str(self.right)]))   # (picking it showed its folder first)

    def test_a_picture_of_two_panes_can_be_made(self):
        shot = self.tmp / "split.png"
        env = dict(os.environ, QT_QPA_PLATFORM="offscreen", REVISH_FILES_DRIVES="", HOME=str(self.tmp), XDG_DATA_HOME=str(self.tmp / "data"),
                   XDG_CONFIG_HOME=str(self.tmp / "config"), XDG_STATE_HOME=str(self.tmp / "state"), XDG_CACHE_HOME=str(self.tmp / "cache"),
                   REVISH_FILES_ROOT=str(self.bare))
        r = subprocess.run([str(FILES), str(self.left), "--split", str(self.right), "--shot", str(shot)], env=env, capture_output=True, text=True, timeout=60)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertGreater(shot.stat().st_size, 2000)


class Niceties(Base):
    def test_an_empty_place_says_what_kind_of_empty(self):
        self.assertEqual(self.dump(self.here)["empty"], "This folder is empty")
        self.assertEqual(self.dump("trash:///")["empty"], "The Trash is empty")
        self.assertEqual(self.dump("recent:///")["empty"], "Nothing opened lately")
        (self.here / "f.txt").write_text("f")
        self.assertEqual(self.dump(self.here)["empty"], "")
        if os.geteuid() != 0:
            locked = self.here / "locked"
            locked.mkdir()
            locked.chmod(0)
            self.addCleanup(locked.chmod, 0o755)
            self.assertEqual(self.dump(locked)["empty"], "This folder cannot be read")

    def test_groups_by_kind_letter_and_date(self):
        (self.here / "zeta").mkdir()
        now = time.time()
        for name, age_days in (("apple.txt", 0), ("Avocado.txt", 40), ("banana.md", 1), ("3d.txt", 400)):
            f = self.here / name
            f.write_text("x")
            os.utime(f, (now - age_days * 86400, now - age_days * 86400))
        self.prefs.parent.mkdir(parents=True)
        self.prefs.write_text(json.dumps({"group": "letter"}))
        state = self.dump(self.here)
        self.assertEqual(state["groups"], ["0–9", "A", "B", "Z"])
        self.assertEqual([e["name"] for e in state["entries"]], ["3d.txt", "apple.txt", "Avocado.txt", "banana.md", "zeta"])   # every file still once
        self.prefs.write_text(json.dumps({"group": "type"}))
        state = self.dump(self.here)
        self.assertEqual(state["groups"][0], "Folders")
        self.assertEqual(len(state["groups"]), 3)
        self.assertEqual(state["entries"][0]["name"], "zeta")
        self.prefs.write_text(json.dumps({"group": "date"}))
        state = self.dump(self.here)
        self.assertEqual(state["groups"][:2], ["Today", "Yesterday"])           # the newest first
        self.assertEqual(len(state["groups"]), 4)
        self.assertEqual(sorted(e["name"] for e in state["entries"]), ["3d.txt", "Avocado.txt", "apple.txt", "banana.md", "zeta"])
        self.assertIn(state["selected"][0], [str(self.here / "apple.txt"), str(self.here / "zeta")])   # a file is selected, never a group's name
        self.prefs.write_text(json.dumps({"group": "nonsense"}))
        self.assertEqual(self.dump(self.here)["groups"], [])
        for view in ("icons", "compact"):                          # the other views keep the order, without the names of groups
            self.prefs.write_text(json.dumps({"group": "letter"}))
            self.assertEqual([e["name"] for e in self.dump(self.here, "--view", view)["entries"]], ["3d.txt", "apple.txt", "Avocado.txt", "banana.md", "zeta"])

    def test_select_by_name_invert_and_all(self):
        for name in ("a.jpg", "b.JPG", "c.txt", "d.md"):
            (self.here / name).write_text(name)
        state = self.do("select-pattern", REVISH_FILES_ANSWER="*.jpg")
        self.assertEqual(sorted(Path(p).name for p in state["selected"]), ["a.jpg", "b.JPG"])        # any case
        out = self.run_files(self.here, "--action", "select-pattern", "--then", "invert-selection", REVISH_FILES_ANSWER="?.txt")
        self.assertEqual(sorted(Path(p).name for p in out["state"]["selected"]), ["a.jpg", "b.JPG", "d.md"])
        state = self.do("select-all")
        self.assertEqual(len(state["selected"]), 4)
        state = self.do("select-pattern", REVISH_FILES_ANSWER="nothing*")
        self.assertEqual(state["selected"], [])

    def test_duplicate_makes_a_numbered_copy_beside_and_undo_takes_it_back(self):
        (self.here / "plan.txt").write_text("plan")
        (self.here / "dir").mkdir()
        (self.here / "dir/x").write_text("x")
        state = self.do("duplicate", self.here / "plan.txt", self.here / "dir")
        self.assertEqual(((self.here / "plan (2).txt").read_text(), (self.here / "dir (2)/x").read_text(), (self.here / "plan.txt").read_text()), ("plan", "x", "plan"))
        out = self.run_files(self.here, "--action", "duplicate", self.here / "plan.txt", "--then", "undo")
        self.assertFalse((self.here / "plan (3).txt").exists())

    def test_the_tabs_of_last_time_come_back_when_no_folder_is_asked_for(self):
        for name in ("one", "two"):
            (self.here / name).mkdir()
        self.run_files(self.here / "one", "--action", "open-tab", self.here / "two", "--close")
        saved = json.loads(self.prefs.read_text())
        self.assertEqual((saved["tabs"], saved["tab"]), ([str(self.here), str(self.here / "two")], 1))
        state = self.dump()                                        # started with no folder
        self.assertEqual((state["tabs"], state["tab"], state["path"]), ([str(self.here), str(self.here / "two")], 1, str(self.here / "two")))
        state = self.dump(self.here / "one")                       # a folder asked for: that folder, alone
        self.assertEqual(state["tabs"], [str(self.here / "one")])
        (self.here / "two").rmdir()                                # one of them gone since: no tabs to bring back
        self.assertEqual(self.dump()["tabs"], [str(self.tmp)])


class InfoPanel(Base):
    def test_the_panel_says_what_is_selected(self):
        from PIL import Image
        Image.new("RGB", (300, 200), (10, 120, 200)).save(self.here / "sky.png")
        (self.here / "notes.txt").write_text("hello")
        (self.here / "dir").mkdir()
        (self.here / "dir/x").write_text("x")
        self.assertFalse(self.dump(self.here)["info"]["shown"])    # off to begin with
        self.prefs.parent.mkdir(parents=True)
        self.prefs.write_text(json.dumps({"info": True}))
        info = self.dump(self.here, "--select", self.here / "notes.txt")["info"]
        self.assertEqual((info["shown"], info["name"]), (True, "notes.txt"))
        self.assertIn("5 B", info["text"])
        self.assertIn(str(self.here), info["text"])
        self.assertIn("rw-", info["text"])
        info = self.dump(self.here, "--select", self.here / "sky.png")["info"]
        self.assertTrue(info["picture"])
        info = self.run_files(self.here, "--action", "select-all")["state"]["info"]
        self.assertEqual(info["name"], "3 selected")
        self.assertIn("1 folders, 2 files", info["text"])
        info = self.dump(self.here / "dir", "--select", self.here / "dir/x")["info"]
        self.assertEqual(info["name"], "x")
        info = self.dump("trash:///")["info"]
        self.assertEqual(info["name"], "Trash")


class GoneFolders(Base):
    def test_a_folder_that_is_not_there_shows_the_nearest_one_that_is(self):
        (self.here / "a").mkdir()
        state = self.dump(self.here, "--select", self.here / "a/b/c/file.txt")
        self.assertEqual((state["path"], state["empty"]), (str(self.here / "a"), "This folder is empty"))
        state = self.dump("/nowhere/at/all/x", "--select", "/nowhere/at/all/x/y.txt")
        self.assertEqual(state["path"], "/")
        self.prefs.parent.mkdir(parents=True)
        self.prefs.write_text(json.dumps({"info": True}))
        self.assertEqual(self.dump(self.here, "--select", self.here / "gone/x.txt")["info"]["name"], "a")   # the first row of the folder it fell back to


class Templates(Base):
    def test_built_in_beginnings_and_your_own_templates(self):
        acts = {a["id"]: a for a in self.run_files(self.here, "--list-actions")["all"]}
        self.assertEqual((acts["template:=script"]["label"], acts["template:=script"]["menu"]), ("Shell Script", "New From Template"))
        self.do("template:=script")
        script = self.here / "script.sh"
        self.assertEqual(script.read_text(), "#!/bin/sh\nset -eu\n\n")
        self.assertTrue(os.access(script, os.X_OK))
        self.do("template:=script")                                # again: a numbered name, the first one untouched
        self.assertTrue((self.here / "script (2).sh").exists())
        self.do("template:=markdown")
        self.assertEqual((self.here / "Note.md").read_text(), "# \n")
        templates = self.tmp / "Templates"
        templates.mkdir()
        (templates / "Letter.odt").write_bytes(b"a letter to start from")
        (templates / "sub").mkdir()
        acts = [a["id"] for a in self.run_files(self.here, "--list-actions")["all"]]
        self.assertIn("template:Letter.odt", acts)
        self.assertNotIn("template:sub", acts)
        state = self.do("template:Letter.odt")
        self.assertEqual((self.here / "Letter.odt").read_bytes(), b"a letter to start from")
        self.assertEqual((state["queue"][0]["kind"], state["queue"][0]["state"]), ("copy", "done"))   # a copy like any other
        self.do("template:Letter.odt")
        self.assertTrue((self.here / "Letter (2).odt").exists() and (templates / "Letter.odt").exists())
        out = self.run_files(self.here, "--action", "template:=text", "--then", "undo")
        self.assertFalse((self.here / "Text.txt").exists())


class DriveBars(Base):
    def test_drives_say_how_full_they_are(self):
        places = {p["label"]: p for p in self.dump(self.here)["places"]}
        used = places["System"]["used"]
        self.assertTrue(0.0 <= used <= 1.0)
        real = os.statvfs("/")
        self.assertAlmostEqual(used, 1 - real.f_bavail / real.f_blocks, delta=0.05)
        self.assertNotIn("used", places["Home"])                   # a folder is not a drive
        self.assertNotIn("used", places["Trash"])


class Questions(Base):
    def test_the_rename_question_opens_wide_enough_with_the_name_selected_not_its_ending(self):
        def shape(name):
            return self.run_files("--ask-shape", name)

        self.assertEqual(shape("report.txt")["stem"], 6)
        self.assertEqual(shape("backup.tar.gz")["stem"], 6)        # the whole double ending stays
        self.assertEqual(shape("Makefile")["stem"], 0)             # no ending: all of it selected
        self.assertEqual(shape(".bashrc")["stem"], 0)
        self.assertGreaterEqual(shape("a.txt")["width"], 460)      # never the narrow stock window
        least = shape("a.txt")
        self.assertGreaterEqual(least["leastWidth"], 500)          # and the window manager may not make it smaller than this:
        self.assertGreaterEqual(least["leastHeight"], 150)         # squeezed, its field was a few pixels high and its buttons cut off
        self.assertGreaterEqual(least["fieldHeight"], 34)
        long_name = "a very long file name that would never have fitted in the small window " * 2 + ".pdf"
        wide = shape(long_name)["width"]
        self.assertGreater(wide, shape("a.txt")["width"])          # wider for a longer name …
        self.assertLessEqual(wide, 900)                            # … up to a limit
        source = (ROOT / "tools/apps/files.cpp").read_text()
        self.assertNotIn("QInputDialog::getText", source)          # every question goes through the wide one


class LiveFolders(Base):
    def test_what_another_program_changes_shows_by_itself(self):
        for name in ("a.txt", "b.txt", "c.txt"):
            (self.here / name).write_text(name)
        state = self.dump(self.here, "--outside", f"+{self.here}/new from outside.txt", f"-{self.here}/b.txt")
        self.assertEqual([e["name"] for e in state["entries"]], ["a.txt", "c.txt", "new from outside.txt"])
        self.assertEqual(state["status"], "a.txt  ·  5 B")            # the selection stayed where it was
        # both panes of a split follow, each its own folder
        other = self.here / "other"
        other.mkdir()
        state = self.dump(self.here, "--split", other, "--outside", f"+{other}/landed.txt")
        self.assertEqual(state["otherEntries"], ["landed.txt"])
        # the Trash view too
        state = self.dump("trash:///", "--outside", f"+{self.tmp}/data/Trash/files/thrown.txt")
        self.assertEqual([e["name"] for e in state["entries"]], ["thrown.txt"])

    def test_several_selected_stay_selected_when_the_folder_is_read_again(self):
        for name in ("a.txt", "b.txt", "c.txt", "d.txt"):
            (self.here / name).write_text(name)
        out = self.run_files(self.here, "--action", "select-pattern", "--then-outside", f"+{self.here}/a2.txt", f"-{self.here}/c.txt",
                             REVISH_FILES_ANSWER="[bd].txt")
        state = out["state"]
        self.assertEqual([e["name"] for e in state["entries"]], ["a.txt", "a2.txt", "b.txt", "d.txt"])
        self.assertEqual(sorted(Path(p).name for p in state["selected"]), ["b.txt", "d.txt"])          # still the two that were chosen
        out = self.run_files(self.here, "--action", "select-pattern", "--then-outside", f"-{self.here}/b.txt", REVISH_FILES_ANSWER="[bd].txt")
        self.assertEqual([Path(p).name for p in out["state"]["selected"]], ["d.txt"])               # one of them gone: the other stays chosen


class Dialogs(Base):
    """Every dialog INDEX opens has a kind with a least size it can never open below. They are all built the way they
    are shown, shown offscreen and measured."""

    LEAST = {"question": (580, 190), "archive": (680, 240), "confirm": (560, 210), "conflict": (640, 280), "notice": (520, 190), "properties": (580, 440),
             "icons": (620, 520), "picture": (880, 600), "details": (720, 440), "menu": (580, 680),
             "share": (560, 300)}
    ALL = {"rename", "new-folder", "new-file", "rename-many", "compress", "select-by-name", "empty-trash", "delete", "close-while-working",
           "name-taken", "notice", "properties", "folder-icon", "picture-for-icon", "job-details", "menu-settings", "drive-share"}

    def test_every_dialog_holds_its_least_size_and_cuts_nothing(self):
        pictures = self.tmp / "pictures"
        pictures.mkdir()
        (self.here / "a folder").mkdir()
        found = self.run_files(self.here, "--dialogs", pictures, QT_QPA_PLATFORM=self.screen(1920, 1080))
        self.assertEqual({d["dialog"] for d in found}, self.ALL)
        for d in found:
            with self.subTest(dialog=d["dialog"]):
                self.assertEqual((d["leastWidth"], d["leastHeight"]), self.LEAST[d["kind"]])        # its kind's promise
                self.assertGreaterEqual(d["minimumWidth"], d["leastWidth"])                        # is what the window manager is told
                self.assertGreaterEqual(d["minimumHeight"], d["leastHeight"])
                self.assertGreaterEqual(d["width"], d["minimumWidth"])                             # and what it opens at
                self.assertGreaterEqual(d["height"], d["minimumHeight"])
                self.assertFalse(d["cut"], "something sticks out of the dialog")
                self.assertFalse(d["squeezed"], "a button, a field or a wrapped text has less room than it needs")
                self.assertGreater((pictures / (d["dialog"] + ".png")).stat().st_size, 1000)

    def screen(self, w, h):                                         # an offscreen screen of this size
        config = self.tmp / f"screen-{w}x{h}.json"
        config.write_text(json.dumps({"screens": [{"name": "s", "x": 0, "y": 0, "width": w, "height": h, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1}]}))
        return f"offscreen:configfile={config}"

    def test_a_dialog_grows_with_the_interface_and_never_past_the_screen(self):
        state = self.tmp / "state/revish"
        state.mkdir(parents=True)
        (state / "app-theme.json").write_text(json.dumps({"uiScale": 125}))
        big = {d["dialog"]: d for d in self.run_files(self.here, "--dialogs", QT_QPA_PLATFORM=self.screen(2560, 1440))}
        self.assertGreaterEqual(big["rename"]["width"], 725)       # 580 at 125 %
        self.assertGreaterEqual(big["picture-for-icon"]["width"], 1100)
        small = {d["dialog"]: d for d in self.run_files(self.here, "--dialogs", QT_QPA_PLATFORM=self.screen(1024, 600))}
        for d in small.values():
            with self.subTest(dialog=d["dialog"]):
                self.assertLessEqual(d["width"], 922)
                self.assertLessEqual(d["height"], 540)

    def test_no_stock_message_or_input_box_is_left_and_every_dialog_passes_through_the_one_helper(self):
        source = (ROOT / "tools/apps/files.cpp").read_text()
        window = source[source.index("class FileManagerWindow"):source.index("} // namespace")]
        for stock in ("QMessageBox", "QInputDialog", "QFileDialog::getOpenFileName", "QColorDialog", "QFontDialog", "QErrorMessage"):
            self.assertNotIn(stock, source, stock)
        # a dialog is only ever made to be handed to one of the builders, each of which ends in holdSize
        import re
        made = len(re.findall(r"\bQDialog (?:dlg|d)\(this\)", window))
        built = len(re.findall(r"build(?:Ask|Choice|Properties|IconChooser|Details|MenuSettings|Share)\((?:dlg|d)[,)]", window))
        self.assertGreater(made, 10)
        self.assertEqual(made, built)
        for builder in ("QLineEdit* buildAsk(", "QList<QPushButton*> buildChoice(", "void buildProperties(", "void buildIconChooser(", "void buildDetails(", "void buildMenuSettings(", "QList<QCheckBox*> buildShare("):
            body = window[window.index(builder):]
            body = body[:body.index("\n    }\n")]
            self.assertIn("holdSize(dlg, ", body, builder)
        for kind in self.LEAST:
            self.assertIn(f'{{"{kind}", {self.LEAST[kind][0]}, {self.LEAST[kind][1]}}}', window)

    def test_a_confirmation_does_nothing_unless_it_is_answered_yes(self):
        (self.here / "doomed.txt").write_text("d")
        self.do("trash", self.here / "doomed.txt")
        trashed = self.tmp / "data/Trash/files/doomed.txt"
        for answer in (None, "Cancel", "nonsense"):                 # no answer, the safe one, something else: nothing goes
            extra = {} if answer is None else {"REVISH_FILES_ANSWER": answer}
            self.run_files("trash:///", "--action", "empty-trash", **extra)
            self.run_files("trash:///", "--action", "delete", trashed, **extra)
            self.assertTrue(trashed.exists(), answer)
        out = self.run_files("trash:///", "--action", "delete", trashed, REVISH_FILES_ANSWER="Delete")
        self.assertFalse(trashed.exists())
        self.assertEqual(list((self.tmp / "data/Trash/info").iterdir()), [])
        (self.here / "a.txt").write_text("a")
        (self.here / "b.txt").write_text("b")
        self.do("trash", self.here / "a.txt", self.here / "b.txt")
        self.run_files("trash:///", "--action", "empty-trash", REVISH_FILES_ANSWER="empty the trash")
        self.assertEqual(list((self.tmp / "data/Trash/files").iterdir()), [])


class QueueComforts(Base):
    def test_speed_and_time_left_read_like_words(self):
        env = dict(os.environ, QT_QPA_PLATFORM="offscreen", REVISH_FILES_DRIVES="", HOME=str(self.tmp), XDG_CONFIG_HOME=str(self.tmp / "config"),
                   XDG_CACHE_HOME=str(self.tmp / "cache"), XDG_DATA_HOME=str(self.tmp / "data"), XDG_STATE_HOME=str(self.tmp / "state"), REVISH_FILES_ROOT=str(self.bare))

        def pace(rate, left):
            return subprocess.run([str(FILES), "--pace", str(rate), str(left)], env=env, capture_output=True, text=True, timeout=30).stdout.strip()

        mb = 1048576
        self.assertEqual(pace(10 * mb, 20 * mb), "·  10.0 MB/s  ·  a few seconds left")
        self.assertEqual(pace(10 * mb, 600 * mb), "·  10.0 MB/s  ·  60 s left")
        self.assertEqual(pace(10 * mb, 3000 * mb), "·  10.0 MB/s  ·  about 5 min left")
        self.assertEqual(pace(1 * mb, 9000 * mb), "·  1.0 MB/s  ·  about 2.5 h left")
        self.assertEqual(pace(10 * mb, 0), "·  10.0 MB/s")
        self.assertEqual(pace(0, 100), "")                         # no speed known yet: nothing is claimed
