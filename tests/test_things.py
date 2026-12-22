"""What the shared menu is made of (ROADMAP 214): the day and time a text names and the links in it (services/when.js), and
what STYX's rules offer for a thing (bin/zoria-helper styx)."""
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RUN = shutil.which("qml6") or shutil.which("qml") or "/usr/lib/qt6/bin/qml"
HELPER = Path(os.environ.get("ZORIA_HELPER_BIN") or ROOT / "bin/zoria-helper")

# now: Tuesday 2026-12-22 16:00
WHEN = {
    "oddać klucze w piątek 14:30": ["2026-12-25", "14:30"], "call Ada tomorrow.": ["2026-12-23", ""], "jutro o 9:05 dentysta": ["2026-12-23", "09:05"],
    "Pojutrze": ["2026-12-24", ""], "we wtorek 15:00": ["2026-12-29", "15:00"], "wtorek 17:00": ["2026-12-22", "17:00"], "in 2026-12-31, 8:00": ["2026-12-31", "08:00"],
    "2020-01-01": [None, ""], "2026-13-40": [None, ""], "at 25:00 or 9:75": [None, ""], "sundayish": [None, ""], "nic": [None, ""], "": [None, ""],
    "w środę": ["2026-12-23", ""], "do niedzieli": ["2026-12-27", ""], "on Monday": ["2026-12-28", ""], "w sobotę i w piątek": ["2026-12-26", ""],
    "call Ada the day after tomorrow 9:00": ["2026-12-24", "09:00"], "Day after tomorrow": ["2026-12-24", ""], "the day after": [None, ""],
}
LEFT = {20000: "1 min", 3570000: "1 h 0 min", 3600000: "1 h 0 min", 21580000: "6 h 0 min", 21540000: "5 h 59 min", 86399000: "24 h 0 min"}      # never "5 h 60 min"
PIECES = {
    "see https://example.org/plan.pdf.": ["https://example.org/plan.pdf"], "(https://en.wikipedia.org/wiki/Hare_(animal))": ["https://en.wikipedia.org/wiki/Hare_(animal)"],
    "/home/a/x.txt and ~/b/c.md:4": ["/home/a/x.txt", "~/b/c.md:4"], "and/or/not": [], "ftp://a.b/c": [], "https:// no": [], "1/2/3 a/b": [], "<a href=\"x\">": [],
    "https://a.b https://c.d": ["https://a.b", "https://c.d"], "plain & <b>text</b>": [], "HTTP://EXAMPLE.org/A": ["HTTP://EXAMPLE.org/A"],
}


class When(unittest.TestCase):
    def test_all(self):
        with tempfile.TemporaryDirectory() as d:
            Path(d, "t.qml").write_text(f'''import QtQml
import "{(ROOT / "services/when.js").as_uri()}" as When
QtObject {{ Component.onCompleted: {{
    const now = new Date(2026, 11, 22, 16, 0)
    const w = {json.dumps(list(WHEN))}.map(t => {{ const f = When.find(t, now); return [f.day ? Qt.formatDate(f.day, "yyyy-MM-dd") : null, f.at] }})
    const p = {json.dumps(list(PIECES))}.map(t => When.pieces(t))
    const l = {json.dumps(list(LEFT))}.map(ms => When.left(ms))
    console.log("OUT" + JSON.stringify([w, p, l])); Qt.quit()
}} }}''')
            r = subprocess.run([RUN, f"{d}/t.qml"], env={"PATH": os.environ["PATH"], "HOME": d, "XDG_RUNTIME_DIR": d, "QT_QPA_PLATFORM": "offscreen", "QT_FORCE_STDERR_LOGGING": "1"}, capture_output=True, text=True, timeout=30)
        self.assertIn("OUT", r.stderr, r)
        when, pieces, left = json.loads(r.stderr.split("OUT", 1)[1].splitlines()[0])
        for (text, want), got in zip(WHEN.items(), when):
            self.assertEqual(got, want, text)
        self.assertEqual(left, list(LEFT.values()))
        for (text, want), got in zip(PIECES.items(), pieces):
            self.assertEqual([p[1] for p in got if p[1]], want, text)
            self.assertEqual("".join(p[0] for p in got), text, "nothing of the text is lost")


class Styx(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name).resolve()
        self.work = self.dir / "my work, two"
        (self.work / "src").mkdir(parents=True)
        (self.work / "src/main.cpp").write_text("int main() {}\n")
        (self.dir / "a.png").write_bytes(b"\x89PNG\0\0")
        (self.dir / "cfg/zoria").mkdir(parents=True)
        (self.dir / "cfg/zoria/weles.conf").write_text(f'[General]\nrecentFolders=/nowhere, "{self.work}"\n')

    def tearDown(self):
        self.tmp.cleanup()

    def ask(self, thing, *args):
        env = {"PATH": os.environ["PATH"], "HOME": str(self.dir), "XDG_CONFIG_HOME": str(self.dir / "cfg")}
        r = subprocess.run([str(HELPER), "styx", *args], input=thing, env=env, capture_output=True, text=True, timeout=10, cwd="/")
        got = json.loads(r.stdout)
        return got, {i["verb"]: i["action"] for i in got.get("items", [])}

    def test_kinds(self):
        got, does = self.ask("src/main.cpp:42")
        self.assertEqual((got["kind"], got["path"], got["line"], got["loc"]), ("file", str(self.work / "src/main.cpp"), 42, ":42"))
        self.assertEqual(got["items"][0]["action"], "weles:open")
        self.assertEqual(does["show"], "index:show")
        got, does = self.ask(f"{self.dir}/a.png")
        self.assertNotIn("weles:open", does.values(), "a picture is not opened as text")
        got, does = self.ask(str(self.dir))
        self.assertTrue(got["dir"])
        self.assertNotIn("send", does)
        got, does = self.ask("https://example.org/plan.pdf\n")
        self.assertEqual([i["verb"] for i in got["items"]], ["default", "download", "task", "remind", "clip", "nox"])
        for text in ("oddać klucze w piątek 14:30", "/not/there", "src/none.cpp", "etc/passwd", "x" * 200000, "two\nlines"):
            got, does = self.ask(text)
            self.assertEqual((got["kind"], list(does)), ("text", ["task", "note", "remind", "search", "clip", "nox"]), text[:40])
        self.assertEqual(self.ask(" \n")[0], {})

    def test_your_rules(self):
        rules = self.dir / "cfg/zoria/styx.rules"
        rules.write_text("kind=text match=.* verb=translate -> port:words\nkind=text match=.* verb=search -> none\nkind=any match=.* verb=task -> alerts:notify\n")
        got, does = self.ask("some words")
        self.assertEqual(does["translate"], "port:words", "a verb of yours is offered")
        self.assertNotIn("search", does, "-> none hides one")
        self.assertEqual(does["task"], "alerts:notify", "yours before ZORIA's")
        self.assertEqual(does["note"], "scribe:note", "a file from before a verb still has it")
        self.assertNotIn("nox", does, "an older verb you left out stays out")

    def test_readers(self):
        (self.dir / "mnt/styx").mkdir(parents=True)
        (self.dir / "mnt/styx/index").write_text("edit\t0\t0\nweb\t2\t5\n")
        got, _ = self.ask("https://example.org", "--mount", str(self.dir / "mnt"))
        self.assertEqual(got["items"][0]["readers"], 2)


if __name__ == "__main__":
    unittest.main()
