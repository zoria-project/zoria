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
FILES = ROOT / "bin/revish-files"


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
        env = dict(os.environ, QT_QPA_PLATFORM="offscreen", HOME=str(self.tmp), XDG_DATA_HOME=str(self.tmp / "data"),
                   XDG_CONFIG_HOME=str(self.tmp / "config"), XDG_STATE_HOME=str(self.tmp / "state"), XDG_CACHE_HOME=str(self.tmp / "cache"),
                   REVISH_FILES_ROOT=str(self.bare), **extra)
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
        return [a["id"] for a in self.run_files(where or self.here, "--list-actions", *paths)["actions"]]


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
        acts = [a["id"] for a in self.run_files("recent:///", "--list-actions", self.here / "one.txt")["actions"]]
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
            env = dict(os.environ, QT_QPA_PLATFORM="offscreen", HOME=str(self.tmp), XDG_DATA_HOME=str(self.tmp / "data"),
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
