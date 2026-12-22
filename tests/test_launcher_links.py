"""What Enter does with a link in the launcher (modules/launcher/links.js): a thing to download is SIPHON's first."""
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
RUN = shutil.which("qml6") or shutil.which("qml") or "/usr/lib/qt6/bin/qml"
SIPHON = ["https://example.org/a.iso", "http://example.org/d/film.mkv?x=1", "magnet:?xt=urn:btih:abc", "https://www.youtube.com/watch?v=abc", "https://youtu.be/abc",
          "https://vimeo.com/123", "https://x.bandcamp.com/track/y", "https://soundcloud.com/who/song", "https://example.org/a.torrent"]
BROWSER = ["https://example.org", "https://example.org/", "https://example.zip", "https://www.youtube.com/", "https://www.youtube.com/results?search_query=a", "https://example.org/read?file=a.zip",
           "https://github.com/a/b/blob/main/x.pdf", "https://soundcloud.com/who", "https://soundcloud.com/who/sets", "https://example.org/article.html"]
NEITHER = ["a.iso", "magnet:", "https:// a", "file:///etc/x.iso", "https://example.org/a b.iso"]


class Links(unittest.TestCase):
    def test_first_row(self):
        with tempfile.TemporaryDirectory() as d:
            Path(d, "t.qml").write_text(f'''import QtQml
import "{(ROOT / "modules/launcher/links.js").as_uri()}" as Links
QtObject {{ Component.onCompleted: {{ console.log("OUT" + JSON.stringify({json.dumps(SIPHON + BROWSER + NEITHER)}.map(s => Links.isLink(s) ? Links.results(s).map(r => r.kind) : []))); Qt.quit() }} }}''')
            r = subprocess.run([RUN, f"{d}/t.qml"], env={"PATH": os.environ["PATH"], "HOME": d, "XDG_RUNTIME_DIR": d, "QT_QPA_PLATFORM": "offscreen", "QT_FORCE_STDERR_LOGGING": "1"}, capture_output=True, text=True, timeout=30)
        self.assertIn("OUT", r.stderr, r)
        got = json.loads(r.stderr.split("OUT", 1)[1].splitlines()[0])
        want = [["siphon"] if s.startswith("magnet") else ["siphon", "web"] for s in SIPHON] + [["web", "siphon"]] * len(BROWSER) + [[]] * len(NEITHER)
        for s, g, w in zip(SIPHON + BROWSER + NEITHER, got, want):
            self.assertEqual(g, w, s)

    def test_web_rows(self):
        """words that look like an address get two rows, the page first; anything else only the search"""
        pages = ["node.js", "github.com", "a.b-c.org:8080/x?y=1", "żółw.pl", "localhost:3000", "x.localhost", "127.0.0.1/a", "[::1]:80", "gemini://example.org/", "about:blank", "example.org#top"]
        words = ["node", "node js", "node.js tutorial", "3.14", "v1.2", "a.b", ".js", "node.", "~/a.txt", "/etc/fstab", "--private", "who: me", "data: mine", "ąę", "e.g. this"]
        with tempfile.TemporaryDirectory() as d:
            Path(d, "t.qml").write_text(f'''import QtQml
import "{(ROOT / "modules/launcher/links.js").as_uri()}" as Links
QtObject {{ Component.onCompleted: {{ console.log("OUT" + JSON.stringify({json.dumps(pages + words)}.map(s => Links.web(s).map(r => [r.kind, r.q === s, !!r.words, r.name.split(" ")[0]])))); Qt.quit() }} }}''')
            r = subprocess.run([RUN, f"{d}/t.qml"], env={"PATH": os.environ["PATH"], "HOME": d, "XDG_RUNTIME_DIR": d, "QT_QPA_PLATFORM": "offscreen", "QT_FORCE_STDERR_LOGGING": "1"}, capture_output=True, text=True, timeout=30)
        self.assertIn("OUT", r.stderr, r)
        got = json.loads(r.stderr.split("OUT", 1)[1].splitlines()[0])
        search = ["web", True, True, "search"]
        for s, g in zip(pages + words, got):
            self.assertEqual(g, [["web", True, False, "open"], search] if s in pages else [search], s)


if __name__ == "__main__":
    unittest.main()
