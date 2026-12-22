"""INDEX as a system file chooser (ZORIA's portal asks it for every app's "Open…" and "Save…"): saving with a name
and the app's types, several files at once, and the types an app takes. Offscreen; INDEX chooses by itself
(--choose-for-test) and shows its bar (--choose-bar-for-test)."""
import json
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from test_files_queue import FILES, ROOT  # noqa: E402


def setUpModule():
    if not os.environ.get("INDEX_BUILT"):                           # built already by whoever runs several suites
        subprocess.run(["sh", str(ROOT / "build.sh")], check=True, stdout=subprocess.DEVNULL)


class Choose(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp(prefix="index-choose-"))
        self.here = self.tmp / "home/Documents"
        (self.here / "notes").mkdir(parents=True)
        for name in ("thesis-draft.html", "list.txt", "cover.png"):
            (self.here / name).write_text("x\n")
        self.env = dict(os.environ, QT_QPA_PLATFORM="offscreen", HOME=str(self.tmp / "home"), XDG_CONFIG_HOME=str(self.tmp / "config"),
                        XDG_CACHE_HOME=str(self.tmp / "cache"), XDG_DATA_HOME=str(self.tmp / "data"), XDG_STATE_HOME=str(self.tmp / "state"),
                        XDG_RUNTIME_DIR=str(self.tmp), ZORIA_FILES_ROOT=str(self.tmp / "none"), ZORIA_FILES_DRIVES="")
        self.env.pop("ZORIA_FILES_ANSWER", None)

    def choose(self, *args, answer=None):
        env = dict(self.env, ZORIA_FILES_ANSWER=answer) if answer else self.env
        r = subprocess.run([str(FILES), str(self.here), *args], env=env, capture_output=True, text=True, timeout=90)
        return r.returncode, r.stdout.splitlines()

    def bar(self, *args):
        code, out = self.choose(*args, "--choose-bar-for-test")
        self.assertEqual(code, 0)
        return json.loads(out[0])

    def test_saving_takes_a_name_into_the_folder_shown(self):
        types = ["--filter", "Web page|*.html;*.htm", "--filter", "Text|*.txt"]
        bar = self.bar("--choose", "save", "--name", "Tree of Life.html", "--title", "Save the page", *types)
        self.assertEqual(bar["button"], "Save")
        self.assertEqual(bar["name"], "Tree of Life.html")
        self.assertEqual(bar["types"], ["Web page", "Text"])
        self.assertEqual(bar["text"], "Into Documents")
        self.assertEqual(bar["shown"], 2)                                # the folder and the web page; not the text or the picture
        self.assertEqual(self.choose("--choose", "save", "--name", "Tree of Life.html", *types, "--choose-for-test", ""),
                         (0, [str(self.here / "Tree of Life.html")]))
        self.assertFalse((self.here / "Tree of Life.html").exists())    # nothing written: the app writes it

    def test_an_existing_name_asks_before_it_is_replaced(self):
        self.assertEqual(self.choose("--choose", "save", "--choose-for-test", "list.txt"), (1, []))        # Cancel
        self.assertEqual(self.choose("--choose", "save", "--choose-for-test", "list.txt", answer="Replace"),
                         (0, [str(self.here / "list.txt")]))
        self.assertEqual((self.here / "list.txt").read_text(), "x\n")

    def test_another_type_swaps_the_names_extension(self):
        self.assertEqual(self.choose("--choose", "save", "--name", "a.html", "--filter", "Web page|*.html", "--filter", "Text|*.txt",
                                     "--choose-for-test", "type:1"), (0, [str(self.here / "a.txt")]))

    def test_a_name_with_a_slash_or_no_name_saves_nothing(self):
        self.assertEqual(self.choose("--choose", "save", "--choose-for-test", "x/y.txt")[0], 1)
        self.assertEqual(self.choose("--choose", "save", "--name", "", "--choose-for-test", "")[0], 1)

    def test_several_files_at_once(self):
        code, out = self.choose("--choose", "file", "--multiple", "--choose-for-test", "list.txt,thesis-draft.html")
        self.assertEqual((code, sorted(out)), (0, sorted([str(self.here / "list.txt"), str(self.here / "thesis-draft.html")])))
        self.assertEqual(self.choose("--choose", "file", "--choose-for-test", "list.txt,thesis-draft.html")[0], 1)   # one only
        bar = self.bar("--choose", "file", "--multiple")
        self.assertEqual((bar["button"], bar["text"]), ("Open", "Select files"))

    def test_the_apps_types_by_pattern_and_by_mime_type(self):
        self.assertEqual(self.choose("--choose", "file", "--filter", "Text|*.txt", "--choose-for-test", "thesis-draft.html")[0], 1)
        self.assertEqual(self.choose("--choose", "file", "--filter", "Text|text/plain", "--choose-for-test", "list.txt"),
                         (0, [str(self.here / "list.txt")]))
        self.assertEqual(self.choose("--choose", "file", "--filter", "Pages|text/*", "--choose-for-test", "thesis-draft.html"),
                         (0, [str(self.here / "thesis-draft.html")]))
        bar = self.bar("--choose", "file", "--filter", "Text|*.txt", "--filter", "All|*", "--filter-current", "1")
        self.assertEqual((bar["type"], bar["shown"]), (1, 4))


if __name__ == "__main__":
    unittest.main()
