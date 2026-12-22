"""Files by their names for the launcher (tools/helper/find.cpp), on a home folder made for the test."""
import json
import os
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HELPER = ROOT / "bin/zoria-helper"
DAY = 86400


class Find(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="zoria-find-")
        self.home = Path(self.tmp.name) / "home"
        self.home.mkdir()

    def tearDown(self):
        self.tmp.cleanup()

    def make(self, name, days=10, text="x", mode=0o644):
        p = self.home / name
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text)
        p.chmod(mode)
        t = time.time() - days * DAY
        os.utime(p, (t, t))
        return p

    def ask(self, *words):
        env = {"PATH": os.environ["PATH"], "HOME": str(self.home), "XDG_DATA_HOME": str(self.home / ".local/share")}
        p = subprocess.Popen([str(HELPER), "find"], env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        out = []
        for w in words:
            p.stdin.write(w + "\n")
            p.stdin.flush()
            while True:
                a = json.loads(p.stdout.readline())
                if a["done"] and a["words"] == w:
                    break
            out.append(a)
        p.stdin.close()
        self.assertEqual(p.wait(5), 0)
        p.stdout.close()
        return out if len(out) > 1 else out[0]

    def names(self, words):
        return [f["name"] for f in self.ask(words)["files"]]

    def test_order(self):
        """the name itself, then those that begin so, then the rest; the later ones first"""
        self.make("a/node.js", 300), self.make("node.js-notes.md", 1), self.make("b/my-node.js", 0)
        self.assertEqual(self.names("node.js"), ["node.js", "node.js-notes.md", "my-node.js"])
        self.make("x/map old.txt", 9), self.make("map new.txt", 2), self.make("map mid.txt", 5)
        self.assertEqual(self.names("map"), ["map new.txt", "map mid.txt", "map old.txt"])

    def test_opened_lately(self):
        """a file opened lately goes before one written later (recently-used.xbel)"""
        a, _ = self.make("plan & 'a' ż.txt", 90), self.make("plan b.txt", 3)
        share = self.home / ".local/share"
        share.mkdir(parents=True)
        href = "file://" + str(a.parent) + "/plan%20&amp;%20&apos;a&apos;%20%C5%BC.txt"
        seen = time.strftime("%Y-%m-%dT%H:%M:%S.000000Z", time.gmtime(time.time() - 60))
        (share / "recently-used.xbel").write_text(f'<xbel>\n<bookmark href="{href}" added="{seen}" modified="{seen}" visited="{seen}">\n</bookmark></xbel>')
        self.assertEqual(self.names("plan"), [a.name, "plan b.txt"])

    def test_dates_of_1970(self):
        """an unpacked source archive may date its files to the very start of the clock, or before: they are there all the same"""
        for n, when in (("ember a.txt", 0), ("ember b.txt", -86400)):
            os.utime(self.make(n), (when, when))
        self.make("ember c.txt", 3)
        self.assertEqual(self.names("ember"), ["ember c.txt", "ember a.txt", "ember b.txt"])

    def test_left_out(self):
        for n in (".secret/moth.txt", ".moth", "node_modules/moth.js", "p/build/moth.o", "p/__pycache__/moth.pyc"):
            self.make(n)
        kept = self.make("p/moth.txt")
        (self.home / "moth-link.txt").symlink_to(kept)
        (self.home / "moth-loop").symlink_to(self.home)
        os.mkfifo(self.home / "moth-pipe")
        self.assertEqual(self.names("moth"), ["moth.txt"])
        self.assertEqual(self.names("node_mod"), [])

    def test_words(self):
        """as INDEX looks: the text as it is written, in any case, also of other letters; nothing in it is a pattern"""
        self.make("Żółw i ŁÓDŹ.txt"), self.make("100% *[a].txt"), self.make("Привет.md")
        for w in ("żółw", "łódź", "ŻÓŁW I", "100% *[", "привет"):
            self.assertEqual(len(self.names(w)), 1, w)
        for w in ("łódź żółw", ".*", "zolw", "żółw  i"):
            self.assertEqual(self.names(w), [], w)

    def test_no_utf8_and_odd_names(self):
        (Path(os.fsdecode(os.fsencode(self.home) + b"/odd\xff.txt"))).write_text("x")
        self.make('odd "q"\nline.txt')
        self.assertEqual(self.names("odd"), ['odd "q"\nline.txt'])

    def test_what_is_told(self):
        self.make("Docs/tale.pdf", 1, "12345"), (self.home / "tales").mkdir(), self.make("tale.PNG", 2)
        a = self.ask("tale")
        by = {f["name"]: f for f in a["files"]}
        self.assertEqual((by["tale.pdf"]["place"], by["tale.pdf"]["size"], by["tale.pdf"]["path"]), ("~/Docs", 5, str(self.home / "Docs/tale.pdf")))
        self.assertEqual((by["tale.PNG"]["place"], by["tale.PNG"]["picture"], by["tale.pdf"]["picture"]), ("~", True, False))
        self.assertEqual((by["tales"]["dir"], by["tales"]["program"], a["more"]), (True, False, 0))

    def test_programs(self):
        """by the ending, or marked to be run and beginning as one; a document from a stick is marked too, and is none"""
        self.make("run1.sh"), self.make("run2.AppImage"), self.make("run3", text="#!/bin/sh\n", mode=0o755)
        self.assertEqual([f["program"] for f in self.ask("run")["files"]], [True] * 3)
        self.make("read1.pdf", mode=0o755), self.make("read2", text="#!/bin/sh\n"), self.make("read3.js")
        self.assertEqual([f["program"] for f in self.ask("read")["files"]], [False] * 3)
        self.make("elf", text="\x7fELF..", mode=0o755)
        self.assertTrue(self.ask("elf")["files"][0]["program"])

    def test_more(self):
        for i in range(12):
            self.make(f"d{i}/leaf {i}.txt", i + 1)
        a = self.ask("leaf")
        self.assertEqual(([f["name"] for f in a["files"]], a["more"]), (["leaf 0.txt", "leaf 1.txt", "leaf 2.txt"], 9))

    def test_letter_by_letter(self):
        self.make("lantern.txt"), self.make("lamp.txt")
        a, b, c = self.ask("la", "lan", "lanx")
        self.assertEqual((len(a["files"]), len(b["files"]), c["files"]), (2, 1, []))

    def test_inside_a_folder(self):
        """a folder, a tab and words: only what is in it or below it; without words its newest files, no folders"""
        self.make("My Notes/moon.md", 5), self.make("My Notes/deep/moon map.txt", 1), self.make("My Notes/moonlight/x.txt", 3), self.make("My Notes 2/moon.md"), self.make("moon.md", 0)
        a = self.ask("~/My Notes\tmoon")
        self.assertEqual([(f["name"], f["place"]) for f in a["files"]][:2], [("moonlight", "~/My Notes"), ("moon map.txt", "~/My Notes/deep")])
        self.assertEqual(sorted(f["name"] for f in a["files"]), ["moon map.txt", "moon.md", "moonlight"])
        self.assertEqual(self.names("~/My Notes\t"), ["moon map.txt", "x.txt", "moon.md"])
        self.assertEqual(self.names("~/My Notes\tm") + self.names("~/Nowhere\tmoon"), self.names("~/My Notes\tmoon"))
        for i in range(12):
            self.make(f"many/leaf {i}.txt", i)
        a = self.ask("~/many\tleaf")
        self.assertEqual((len(a["files"]), a["more"]), (8, 4))

    def test_a_path_being_typed(self):
        self.make("Documents/trips/x"), self.make("Downloads/x"), self.make("Desk Top/x"), self.make("dokumenty"), self.make(".config/x")
        self.assertEqual(self.names("~/Do"), ["Documents", "Downloads"])
        self.assertEqual(self.names("~/"), ["Desk Top", "Documents", "Downloads"])
        a = self.ask("~/documents/")
        self.assertEqual((self.names("~/documents/"), a["exact"]), (["trips"], "~/Documents"))
        a = self.ask("~/Documents")
        self.assertEqual(([f["place"] + "/" + f["name"] for f in a["files"]], a["exact"], a["label"]), (["~/Documents"], "~/Documents", ""))
        self.assertEqual(self.names("~/.con"), [])

    def test_a_folder_then_words(self):
        """never while a longer folder's name may still be meant, and never inside a longer path"""
        self.make("My/x"), self.make("My Music/x"), self.make("My Music/old songs/x")
        for typed, label in (("~/My", ""), ("~/My ", ""), ("~/My m", ""), ("~/My p", "~/My"), ("~/my music ", "~/My Music"), ("~/My Music plan b", "~/My Music"),
                             ("~/My Music/old", ""), ("~/My Music/old songs moon", "~/My Music/old songs"), ("~/My p/x", ""), ("~/Nothing here", "")):
            self.assertEqual(self.ask(typed)["label"], label, typed)

    def test_quick(self):
        """20 000 files: the answer to the next letter comes before it could be missed"""
        for i in range(200):
            d = self.home / f"many{i % 10}" / f"sub{i}"
            d.mkdir(parents=True)
            for k in range(100):
                (d / f"thing {i}-{k}.txt").touch()
        p = subprocess.Popen([str(HELPER), "find", str(self.home)], env={"PATH": os.environ["PATH"], "HOME": str(self.home)}, stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        p.stdin.write("th\n"), p.stdin.flush()
        while not json.loads(p.stdout.readline())["done"]:
            pass
        t0 = time.time()
        p.stdin.write("thing 19\n"), p.stdin.flush()
        a = json.loads(p.stdout.readline())
        took = time.time() - t0
        p.stdin.close(), p.wait(5), p.stdout.close()
        self.assertEqual(a["more"] + 3, 1100)
        self.assertLess(took, 0.5)


if __name__ == "__main__":
    unittest.main()
