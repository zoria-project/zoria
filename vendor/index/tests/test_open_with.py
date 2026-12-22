"""INDEX asked which program opens something (--choose program; ZORIA's portal asks it for every app). Offscreen, with
programs, defaults and a home of the test's own: never your mimeapps.list."""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_files_queue import FILES, ROOT  # noqa: E402

APPS = {"viewer": ("Document Viewer", "MimeType=application/pdf;"), "trawl": ("TRAWL", "GenericName=Web Browser\nMimeType=application/pdf;x-scheme-handler/https;"),
        "paint": ("Paint", ""), "helper": ("Quiet Helper", "NoDisplay=true"), "gone": ("Gone", "Hidden=true"), "fox": ("Fox", "")}


def setUpModule():
    if "ZORIA_FILES_BIN" not in os.environ:
        subprocess.run(["sh", str(ROOT / "build.sh")], check=True, stdout=subprocess.DEVNULL)


class OpenWith(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory(prefix="index-openwith-")
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        apps = self.tmp / "data/applications"
        apps.mkdir(parents=True)
        (self.tmp / "config").mkdir()
        (self.tmp / "data/mime").symlink_to("/usr/share/mime")              # the system's kinds of file, and none of its programs
        for id_, (name, more) in APPS.items():
            (apps / f"{id_}.desktop").write_text(f"[Desktop Entry]\nType=Application\nName={name}\nExec={id_} %u\n{more}\n[Desktop Action x]\nName=Not this\n")
        (self.tmp / "config/mimeapps.list").write_text("# mine\n[Added Associations]\nimage/png=paint.desktop;\n\n[Default Applications]\nimage/png=paint.desktop\napplication/pdf=viewer.desktop\n")
        self.env = {"PATH": "/usr/bin:/bin", "LANG": "C.UTF-8", "QT_QPA_PLATFORM": "offscreen", "HOME": str(self.tmp / "home"), "XDG_CONFIG_HOME": str(self.tmp / "config"),
                    "XDG_DATA_HOME": str(self.tmp / "data"), "XDG_DATA_DIRS": str(self.tmp / "none"), "XDG_STATE_HOME": str(self.tmp / "state"),
                    "XDG_CACHE_HOME": str(self.tmp / "cache"), "XDG_RUNTIME_DIR": str(self.tmp), "ZORIA_FILES_ROOT": str(self.tmp / "none")}

    def ask(self, steps, *args, env=None):
        r = subprocess.run([str(FILES), "--choose", "program", *args, "--program-for-test", steps], env={**self.env, **(env or {})}, capture_output=True, text=True, timeout=60)
        self.assertNotIn("Sanitizer", r.stderr)
        return r.returncode, r.stdout.strip()

    def state(self, steps, *args):
        code, out = self.ask(steps, *args)
        self.assertEqual(code, 1)
        return json.loads(out)

    PDF = ("--mime", "application/pdf", "--for", "/home/me/raport.pdf", "--from", "fox", "trawl", "viewer")

    def test_the_ones_that_fit_the_usual_one_first(self):
        s = self.state("", *self.PDF)
        self.assertEqual(s["what"], "raport.pdf, from Fox")
        self.assertEqual(s["rows"], ["[For this kind of file]", "viewer", "trawl", "[All programs]"])
        self.assertEqual((s["current"], s["note"], s["always"], s["canOpen"]), ("viewer", "usual", "Always for PDF files", True))
        self.assertEqual(self.ask("open", *self.PDF), (0, "viewer"))
        self.assertEqual(self.ask("down,open", *self.PDF), (0, "trawl"))
        self.assertEqual(self.ask("up,up,down,open", *self.PDF), (0, "trawl"))                 # the top holds; a heading is stepped over

    def test_all_programs_and_the_search(self):
        s = self.state("all", *self.PDF)
        self.assertEqual(s["rows"], ["[For this kind of file]", "viewer", "trawl", "[All programs]", "fox", "paint"])    # hidden and removed ones are not listed
        self.assertEqual(self.state("down,down,open", *self.PDF)["current"], "fox")           # Enter on "All programs" unfolds it
        self.assertEqual(self.state("type:PAI", *self.PDF)["rows"], ["paint"])
        self.assertEqual(self.state("type:browser", *self.PDF)["rows"], ["trawl"])
        s = self.state("type:nothing like it,open", *self.PDF)
        self.assertEqual((s["rows"], s["canOpen"]), (["[No program by that name]"], False))
        self.assertEqual(self.ask("type:paint,open", *self.PDF), (0, "paint"))

    def test_nothing_that_fits_shows_them_all(self):
        s = self.state("", "--mime", "application/octet-stream", "--for", "/x/blob")
        self.assertEqual((s["rows"], s["always"]), (["[All programs]", "viewer", "fox", "paint", "trawl"], ""))          # and no "always" for no kind at all

    def test_without_a_default_the_one_taken_last_comes_first(self):
        s = self.state("", "--mime", "text/x-odd", "--usual", "fox", "trawl", "fox")
        self.assertEqual((s["rows"][1:3], s["note"]), (["fox", "trawl"], "usual"))
        self.assertEqual(self.state("", "--mime", "application/pdf", "--usual", "trawl", "trawl", "viewer")["current"], "viewer")

    def test_an_entry_the_portal_names_and_menus_hide(self):
        self.assertEqual(self.state("", "--mime", "a/b", "helper", "not-there")["rows"], ["[For this kind of file]", "helper", "[All programs]"])

    def test_a_link_shows_only_where_it_leads(self):
        s = self.state("", "--mime", "x-scheme-handler/https", "--for", "https://me:secret@example.org/a?token=1", "trawl")
        self.assertEqual((s["what"], s["always"], s["rows"][0]), ("example.org", "Always for web links", "[For this kind of link]"))

    def test_always_is_kept_in_both_places_and_nothing_else_changes(self):
        base = self.tmp / "base"
        base.mkdir()
        both = {"ZORIA_BASE_CONFIG_HOME": str(base)}
        was = (self.tmp / "config/mimeapps.list").read_text()
        self.assertEqual(self.ask("down,open", *self.PDF, env=both), (0, "trawl"))
        self.assertEqual((self.tmp / "config/mimeapps.list").read_text(), was)                 # this once: nothing written
        self.assertFalse((base / "mimeapps.list").exists())
        self.assertEqual(self.ask("down,always,open", *self.PDF, env=both), (0, "trawl\nalways"))
        self.assertEqual((self.tmp / "config/mimeapps.list").read_text(), was.replace("pdf=viewer", "pdf=trawl"))
        self.assertEqual((base / "mimeapps.list").read_text(), "[Default Applications]\napplication/pdf=trawl.desktop\n")
        self.ask("always,open", "--mime", "x-scheme-handler/https", "trawl", env=both)
        for kind in ("http", "https"):
            self.assertIn(f"x-scheme-handler/{kind}=trawl.desktop\n", (base / "mimeapps.list").read_text())

    def test_a_list_that_cannot_be_read_is_not_written_over(self):
        f = self.tmp / "config/mimeapps.list"
        was = f.read_text()
        f.chmod(0)
        self.assertEqual(self.ask("always,open", *self.PDF), (0, "trawl\nalways"))                    # which is usual cannot be known; it opens all the same
        f.chmod(0o600)
        self.assertEqual(f.read_text(), was)


if __name__ == "__main__":
    unittest.main()
